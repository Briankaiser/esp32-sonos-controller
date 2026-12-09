#include "https_net.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <string.h>

#include <esp_heap_caps.h>
#include "../policy.h"
#include "../../tls_gate.h"

#ifdef OPENSONOS_BENCH_UPDATES
// Bench builds only: talk to a mock release server that presents a test CA. The
// image carries a marker so scripts/release.py can refuse to publish it.
#if __has_include("bench_ca_generated.h")
#include "bench_ca_generated.h"
#else
static const char kBenchCaPem[] = "";
#endif
extern const char kBenchMarker[];
const char kBenchMarker[] = "OPENSONOS_BENCH_UPDATES_ENABLED";
#endif

// The IDF's default certificate bundle, compiled into the Arduino core's libmbedtls.
extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[]   asm("_binary_x509_crt_bundle_end");

namespace release {

namespace {

constexpr uint32_t kGateWaitMs   = 30000;
constexpr uint32_t kConnectMs    = 10000;
constexpr uint32_t kReadMs       = 15000;

#ifdef OPENSONOS_BENCH_UPDATES
bool host_allowed_bench(const char* url) {
    (void)*(volatile const char*)kBenchMarker;   // keep the marker in the image
    // Bench builds trust exactly the host of OPENSONOS_RELEASE_BASE_URL.
    static const char kBase[] = OPENSONOS_RELEASE_BASE_URL;
    return strncmp(url, kBase, strchr(kBase + 8, '/') ? static_cast<size_t>(strchr(kBase + 8, '/') - kBase) : sizeof(kBase) - 1) == 0;
}
#endif

// Receives HTTPClient's body writes and forwards them to the sink, enforcing the
// byte cap. Returning 0 makes HTTPClient::writeToStream stop with an error.
class CallbackStream : public Stream {
public:
    CallbackStream(Net::BodySink sink, void* ctx, size_t max_bytes)
        : sink_(sink), ctx_(ctx), max_(max_bytes) {}

    size_t write(const uint8_t* data, size_t len) override {
        if (too_large_ || stopped_) return 0;
        if (total_ + len > max_) { too_large_ = true; return 0; }
        if (!sink_(ctx_, data, len)) { stopped_ = true; return 0; }
        total_ += len;
        // Downloading a firmware image keeps this priority-1 core-0 task busy for
        // seconds (TLS decrypt + flash write, data always ready). Without a pause
        // IDLE0 never runs and the task watchdog resets the device mid-install.
        if (total_ / kLogEveryBytes != (total_ - len) / kLogEveryBytes) {
            Serial.printf("[Net] %u bytes at %lu ms\n", (unsigned)total_, (unsigned long)millis());
        }
        since_yield_ += len;
        if (since_yield_ >= kYieldEveryBytes) { since_yield_ = 0; vTaskDelay(1); }
        return len;
    }
    size_t write(uint8_t b) override { return write(&b, 1); }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

    bool too_large() const { return too_large_; }
    bool stopped() const { return stopped_; }

private:
    Net::BodySink sink_;
    void*         ctx_;
    size_t        max_;
    size_t        total_ = 0;
    size_t        since_yield_ = 0;
    static constexpr size_t kYieldEveryBytes = 8 * 1024;
    static constexpr size_t kLogEveryBytes   = 256 * 1024;
    bool          too_large_ = false;
    bool          stopped_ = false;
};

// Splits "https://host/path" (port 443 only). Returns false for anything else.
bool split_url(const char* url, String* host, uint16_t* port, String* path) {
    if (strncmp(url, "https://", 8) != 0) return false;
    const char* h = url + 8;
    const char* slash = strchr(h, '/');
    String hostport = slash ? String(h).substring(0, slash - h) : String(h);
    *port = 443;
    const int colon = hostport.indexOf(':');
    if (colon >= 0) {
#ifdef OPENSONOS_BENCH_UPDATES
        // Bench builds only: the mock release server listens on a non-default port.
        const long p = hostport.substring(colon + 1).toInt();
        if (p <= 0 || p > 65535) return false;
        *port = static_cast<uint16_t>(p);
        hostport = hostport.substring(0, colon);
#else
        return false;                                  // only the default port
#endif
    }
    if (hostport.isEmpty()) return false;
    *host = hostport;
    *path = slash ? String(slash) : String("/");
    return true;
}

// Reads a Content-Length body into `body` without ever spinning.
bool read_body(HTTPClient& http, NetworkClientSecure& client, CallbackStream& body, size_t expected) {
    constexpr size_t   kChunk   = 4096;
    constexpr uint32_t kStallMs = 20000;     // no bytes for this long = give up
    uint8_t* buf = static_cast<uint8_t*>(heap_caps_malloc(kChunk, MALLOC_CAP_SPIRAM));
    if (!buf) buf = static_cast<uint8_t*>(heap_caps_malloc(kChunk, MALLOC_CAP_8BIT));
    if (!buf) return false;
    Stream* stream = http.getStreamPtr();
    size_t got = 0;
    uint32_t last_data = millis();
    bool ok = false;
    while (got < expected) {
        const int avail = stream->available();
        if (avail <= 0) {
            if (!client.connected() && stream->available() <= 0) break;          // closed short
            if (millis() - last_data > kStallMs) {
                Serial.printf("[Net] stalled at %u of %u bytes\n", (unsigned)got, (unsigned)expected);
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        size_t want = static_cast<size_t>(avail);
        if (want > kChunk) want = kChunk;
        if (want > expected - got) want = expected - got;
        const int n = stream->readBytes(buf, want);
        if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
        if (body.write(buf, static_cast<size_t>(n)) != static_cast<size_t>(n)) break;   // sink stopped
        got += static_cast<size_t>(n);
        last_data = millis();
    }
    ok = got == expected;
    heap_caps_free(buf);
    return ok;
}

bool is_redirect(int code) { return code == 301 || code == 302 || code == 303 || code == 307 || code == 308; }

}  // namespace

bool url_allowed(const char* url) {
#ifdef OPENSONOS_BENCH_UPDATES
    return host_allowed_bench(url);
#else
    return redirect_target_allowed(url);
#endif
}

Net::Status HttpsNet::get(const char* url, size_t max_bytes, BodySink sink, void* ctx) {
    // Serialise with art/lyrics fetches and wait for internal-RAM headroom.
    tls_gate::Guard gate(true, kGateWaitMs);
    if (!gate.ok()) return Status::kMemoryWaitGaveUp;

    String current = url;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        if (!url_allowed(current.c_str())) return Status::kRedirectRefused;
        String host, path;
        uint16_t port = 443;
        if (!split_url(current.c_str(), &host, &port, &path)) return Status::kRedirectRefused;

        // One TLS session at a time: the client for this hop is destroyed (freeing
        // its internal RAM) before the next hop's is created.
        NetworkClientSecure client;
#ifdef OPENSONOS_BENCH_UPDATES
        client.setCACert(kBenchCaPem);
#else
        client.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
#endif
        client.setTimeout(kReadMs / 1000);
        client.setHandshakeTimeout(kConnectMs / 1000);

        HTTPClient http;
        http.setReuse(false);
        http.setUserAgent("OpenSonosController");
        http.setConnectTimeout(kConnectMs);
        http.setTimeout(kReadMs);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        const char* wanted[] = {"Location"};
        http.collectHeaders(wanted, 1);
        if (!http.begin(client, host, port, path, true)) return Status::kUnreachable;

        const int code = http.GET();
        if (code < 0) {
            char err[64] = {0};
            const int tls_err = client.lastError(err, sizeof(err));
            http.end();
            // mbedTLS X.509/SSL errors are in the -0x1000..-0x7FFF range; smaller
            // magnitudes are socket/DNS/timeout failures.
            return tls_err <= -0x1000 ? Status::kTlsFailed : Status::kUnreachable;
        }
        if (is_redirect(code)) {
            String loc = http.header("Location");
            http.end();
            if (loc.isEmpty()) return Status::kRedirectRefused;
            current = loc;       // validated at the top of the next iteration
            continue;
        }
        if (code == 404) { http.end(); return Status::kNotFound; }
        if (code != 200) { http.end(); return Status::kUnreachable; }

        CallbackStream body(sink, ctx, max_bytes);
        const int expected = http.getSize();
        Serial.printf("[Net] %s%s -> 200, %d bytes, internal free %u\n", host.c_str(), path.c_str(),
                      expected, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        bool complete = false;
        if (expected > 0) {
            // HTTPClient::writeToStream busy-spins in Stream::readBytes whenever the
            // network is slower than the CPU, which starved IDLE0 and tripped the task
            // watchdog on hardware. Read only what is available and sleep otherwise;
            // a stalled connection fails after kStallMs instead of spinning.
            complete = read_body(http, client, body, static_cast<size_t>(expected));
        } else {
            complete = http.writeToStream(&body) >= 0;       // chunked / unknown length
        }
        http.end();
        if (body.too_large()) return Status::kTooLarge;
        if (body.stopped()) return Status::kAborted;
        return complete ? Status::kOk : Status::kUnreachable;
    }
    return Status::kRedirectRefused;    // too many hops
}

}  // namespace release
