#include "update_task.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_task_wdt.h>

#include "../schedule.h"
#include "../state.h"
#include "../updater.h"
#include "health.h"
#include "https_net.h"
#include "time_sync.h"
#include "update_sink.h"
#include "verify_mbedtls.h"
#include "../../fw_version.h"
#include "../../input_activity.h"
#include "../../ota.h"
#include "../../prefs.h"
#include "../../tls_gate.h"

namespace release {

namespace {

constexpr uint32_t kTickMs        = 1000;
constexpr uint32_t kIdleNeededMs  = 60u * 1000u;
constexpr uint32_t kOverlayLeadMs = 150;     // let the interface task draw the notice first

#ifdef OPENSONOS_BENCH_UPDATES
constexpr uint32_t kBenchPollMs = 60u * 1000u;   // bench builds poll every minute
#endif

// Flash sink that shows the shared "Updating firmware" notice around the write.
class OnlineSink : public UpdateSink {
public:
    bool begin(size_t total) override {
        if (!UpdateSink::begin(total)) return false;
        ota::set_active(true);
        vTaskDelay(pdMS_TO_TICKS(kOverlayLeadMs));
        return true;
    }
    void abort() override {
        UpdateSink::abort();
        ota::set_active(false);            // the interface task removes the notice
    }
};

// A check is a few long CPU-bound stretches (TLS handshakes, decrypting and
// flashing ~2 MB) on core 0. On hardware the task watchdog (5 s on IDLE0) fired
// mid-download even with the task at idle priority, so the timeout is relaxed for
// the duration of a check and restored afterwards.
class WatchdogRelaxed {
public:
    WatchdogRelaxed()  { apply(kRelaxedMs); }
    ~WatchdogRelaxed() { apply(kNormalMs); }
private:
    static constexpr uint32_t kRelaxedMs = 60000;
    static constexpr uint32_t kNormalMs  = 5000;
    static void apply(uint32_t ms) {
        const esp_task_wdt_config_t cfg = {ms, 0x3 /* both idle tasks */, true};
        esp_task_wdt_reconfigure(&cfg);
    }
};

bool env_clock_set() { return time_sync::is_set(); }
bool env_enabled()   { return state::snapshot().enabled; }
bool env_pending()   { return state::snapshot().pending_verify; }
bool env_idle() {
    return input_activity::idle_for_ms() >= kIdleNeededMs && !tls_gate::in_use();
}

void task_main(void*) {
    static HttpsNet net;
    static OnlineSink sink;
    Schedule schedule;
    schedule.start(millis());

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kTickMs));
        health::tick();   // confirms a pending image whether or not Online Updates is on

        const Snapshot snap = state::snapshot();
        schedule.set_enabled(snap.enabled, millis());
        if (!snap.enabled || WiFi.status() != WL_CONNECTED) continue;

        time_sync::begin();                               // a no-op after the first call
#ifndef OPENSONOS_BENCH_UPDATES
        if (!schedule.due(millis())) continue;
#else
        static uint32_t last_bench = 0;
        if (millis() - last_bench < kBenchPollMs && last_bench != 0) continue;
        last_bench = millis();
#endif

        UpdaterEnv env{&net, &sink, verify_with_trusted_keys, nullptr, fw::version(), fw::board(),
                       snap.channel, health::load_rollback_memory(), env_clock_set, env_idle, env_enabled,
                       default_manifest_url, url_allowed, env_pending};
        Serial.printf("[Update] checking (%s channel) at %lu ms\n", channel_str(snap.channel),
                      (unsigned long)millis());
        UpdateOutcome out;
        {
            WatchdogRelaxed relaxed;
            out = run_update_check(env);
        }

        if (out.manifest_ok) state::set_latest_version(out.latest_version);
        if (out.result != Result::kNone) {
            state::record_check(out.result, millis());
            Serial.printf("[Update] check: %s\n", result_str(out.result));
        }
        schedule.on_result(out.result == Result::kNone ? Result::kUpToDate : out.result,
                           millis(), esp_random());

        if (out.reboot) {
            prefs::set_install_source(1, String(out.latest_version));
            Serial.printf("[Update] installed %s — restarting\n", out.latest_version);
            vTaskDelay(pdMS_TO_TICKS(500));
            ESP.restart();
        }
    }
}

}  // namespace

void start_update_task() {
    // 12 KB: HTTPClient + the TLS handshake call chain are stack-hungry; the TLS
    // buffers themselves live in PSRAM / the heap, not here.
    // Priority 0 (the idle priority): this is background work, and a TLS handshake
    // or an image download is long CPU-bound stretches. Above idle it starved IDLE0
    // and tripped the task watchdog mid-install; at idle priority it time-slices
    // with IDLE0 and everything else on core 0 pre-empts it.
    xTaskCreatePinnedToCore(task_main, "Update", 12288, nullptr, 0, nullptr, 0);
}

}  // namespace release
