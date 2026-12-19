#include "ota.h"

#include <Update.h>
#include <atomic>
#include <new>
#include <esp_heap_caps.h>
#include "services/prefs.h"
#include "services/display_recovery.h"
#include "services/fw_version.h"
#include "services/release/lan_upload.h"
#include "services/release/state.h"
#include "services/release/device/update_sink.h"
#include "services/release/device/verify_mbedtls.h"

namespace ota {

static WebServer*          s_srv        = nullptr;
static bool                s_ota_auth   = false;
static std::atomic<bool>   s_ota_active{false};  // acquire/release across cores

// One upload at a time; the object (it owns a 4 KB manifest buffer) lives in
// PSRAM only for the duration of a request.
static release::LanUpload*      s_up = nullptr;
static release::UpdateSink      s_sink;

// Length-constant string comparison to prevent timing oracle on the password.
static bool ct_equal(const char* a, const char* b) {
    size_t la = strlen(a), lb = strlen(b);
    uint8_t diff = (la != lb) ? 1u : 0u;
    size_t  n    = (la < lb) ? la : lb;
    for (size_t i = 0; i < n; i++) {
        diff |= static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(b[i]);
    }
    return diff == 0;
}

static void end_request() {
    if (s_up) {
        s_up->~LanUpload();
        heap_caps_free(s_up);
        s_up = nullptr;
    }
    s_ota_auth = false;
}

void set_active(bool active) {
    if (active) { s_ota_active.store(true, std::memory_order_release); return; }
    // A write that ends without rebooting (failed or aborted) can leave the panel's
    // scan-out shifted; a successful install reboots and never gets here.
    if (s_ota_active.exchange(false, std::memory_order_acq_rel))
        display_recovery::request(display_recovery::Reason::kFirmwareWrite);
}

void register_handler(WebServer& server) {
    s_srv = &server;

    const char* hdrs[] = {"X-OTA-Password", "Content-Type", "X-OTA-Unsigned"};
    server.collectHeaders(hdrs, 3);

    // Response handler runs after the upload is fully received.
    auto on_complete = []() {
        if (!s_ota_auth || !s_up) {
            end_request();
            s_srv->send(401, "text/plain", "Unauthorized");
            return;
        }
        const release::LanUpload::Status st = s_up->finish();
        if (st != release::LanUpload::Status::kComplete) {
            char body[160];
            snprintf(body, sizeof(body), "%s: %s", release::result_str(s_up->result()), s_up->message());
            Serial.printf("[OTA] refused — %s\n", body);
            end_request();
            set_active(false);
            s_srv->send(400, "text/plain", body);
            return;
        }

        // Record how this image arrived. Signed: the manifest names its version.
        // Unsigned: the new image's version is unknown here; "?" is replaced with
        // the running version on the first boot of that image (see main.cpp).
        const bool signed_mode = s_up->signed_mode();
        prefs::set_install_source(signed_mode ? 2 : 3, signed_mode ? String(s_up->manifest().version) : String("?"));
        prefs::clear_rollback_memory();   // an operator install ends any rolled-back block
        end_request();
        s_srv->send(200, "text/plain", "OK");
        delay(100);
        ESP.restart();
    };

    // Upload handler receives each multipart part in chunks.
    // Guard: WebServer also calls _ufn via the raw() path for non-multipart POSTs,
    // where _currentUpload is null.  Calling upload() then crashes.  Return early
    // for non-multipart; s_ota_auth stays false and on_complete sends 401.
    auto on_upload = []() {
        if (s_srv->header("Content-Type").indexOf("multipart") < 0) return;
        HTTPUpload& upload = s_srv->upload();
        if (upload.status == UPLOAD_FILE_START) {
            if (!s_up) {
                // First part of this request: authenticate before anything is parsed.
                s_ota_auth = ct_equal(s_srv->header("X-OTA-Password").c_str(), prefs::ota_pass().c_str());
                if (!s_ota_auth) return;
                void* mem = heap_caps_malloc(sizeof(release::LanUpload), MALLOC_CAP_SPIRAM);
                if (!mem) mem = heap_caps_malloc(sizeof(release::LanUpload), MALLOC_CAP_8BIT);
                if (!mem) { s_ota_auth = false; return; }
                const release::LanUpload::Config cfg{
                    fw::version(), fw::board(), release::verify_with_trusted_keys, nullptr, &s_sink,
                    s_srv->header("X-OTA-Unsigned") == "1",
                    release::state::snapshot().pending_verify};
                s_up = new (mem) release::LanUpload(cfg);
            }
            if (!s_ota_auth) return;
            s_up->part_start(upload.name.c_str());
            if (s_up->writing() && !s_ota_active.load(std::memory_order_acquire)) {
                // Flash writes are about to begin (the manifest, if any, verified):
                // show the updating overlay and give the UI task a moment to draw it.
                set_active(true);
                Serial.println("[OTA] update started");
                delay(100);
            }
        } else if (upload.status == UPLOAD_FILE_WRITE) {
            if (s_ota_auth && s_up) s_up->part_data(upload.buf, upload.currentSize);
        } else if (upload.status == UPLOAD_FILE_END) {
            if (s_ota_auth && s_up) {
                s_up->part_end();
                Serial.printf("[OTA] part complete — %u bytes\n", (unsigned)upload.totalSize);
            }
        } else if (upload.status == UPLOAD_FILE_ABORTED) {
            if (s_up) s_up->abort();
            set_active(false);
            end_request();
        }
    };

    server.on("/update", HTTP_POST, on_complete, on_upload);
}

bool is_active() { return s_ota_active.load(std::memory_order_acquire); }

} // namespace ota
