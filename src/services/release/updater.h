#pragma once

#include <stdint.h>
#include <stddef.h>
#include "installer.h"
#include "manifest.h"
#include "policy.h"
#include "result.h"

// One online-update check, and the install if it finds an eligible release.
// Pure orchestration over injected hooks (network, flash, clock, idle), so the
// whole decision sequence is host-testable. The device supplies the hooks.
namespace release {

// HTTPS GET with redirects handled by the implementation (validated TLS, at most
// kMaxRedirects hops, allow-listed hosts only).
class Net {
public:
    enum class Status : uint8_t {
        kOk,
        kNotFound,           // HTTP 404
        kUnreachable,        // connect/DNS/timeout/other HTTP error
        kTlsFailed,          // certificate or handshake failure
        kRedirectRefused,    // a hop left HTTPS or the host allow-list, or too many hops
        kMemoryWaitGaveUp,   // internal-RAM headroom did not return in time
        kTooLarge,           // body exceeded max_bytes
        kAborted,            // the body sink asked to stop
    };
    using BodySink = bool (*)(void* ctx, const uint8_t* data, size_t len);   // false = stop

    virtual ~Net() {}
    virtual Status get(const char* url, size_t max_bytes, BodySink sink, void* ctx) = 0;
};

struct UpdaterEnv {
    Net*        net;
    FlashSink*  sink;
    VerifyFn    verify;
    void*       verify_ctx;
    const char* running_version;
    const char* running_board;
    Channel     channel;
    RollbackMemory rollbacks;
    bool (*clock_set)();          // wall clock has been synchronised
    bool (*idle)();               // no recent input and no art/lyrics fetch in flight
    bool (*enabled)();            // Online Updates still on (polled during a download)
    // Builds the manifest URL for (channel, board) into buf.
    bool (*manifest_url)(char* buf, size_t cap, Channel channel, const char* board);
    // True if a URL named by a signed manifest may be fetched.
    bool (*url_allowed)(const char* url);
    // True while the running image is awaiting confirmation (optional).
    bool (*pending)() = nullptr;
};

struct UpdateOutcome {
    Result   result      = Result::kNone;   // kNone = nothing to record (e.g. turned off mid-download)
    bool     reboot      = false;           // an image was installed: restart into it
    bool     manifest_ok = false;           // a verified manifest was obtained
    char     latest_version[24] = {0};      // its version, when manifest_ok
};

// Runs one check. Blocking; call from a core-0 worker only (see update_tick).
UpdateOutcome run_update_check(const UpdaterEnv& env);

// Maps a transport status to the result reported on /status.
Result net_status_result(Net::Status s);

// "https://github.com/<owner>/<repo>/releases/download/channel-<channel>/manifest-<board>.signed"
// Returns false if it does not fit. The base can be replaced for bench builds.
bool default_manifest_url(char* buf, size_t cap, Channel channel, const char* board);

}  // namespace release
