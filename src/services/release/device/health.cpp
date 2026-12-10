#include "health.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_ota_ops.h>

#include "../boot_health.h"
#include "../state.h"
#include "../../fw_version.h"
#include "../../prefs.h"

// Keep the new image pending (do not let the Arduino core auto-confirm it at
// startup) so the bootloader can roll it back if it never proves healthy.
extern "C" bool verifyRollbackLater() { return true; }

#ifdef OPENSONOS_BENCH_CRASH_UNCONFIRMED
// Test-only (env crowpanel_21_round_crashtest, never released): the marker keeps
// scripts/release.py from ever shipping this image.
extern "C" const char kBenchCrashMarker[] __attribute__((used)) = "OPENSONOS_BENCH_CRASH_ENABLED";
#endif

namespace release::health {
namespace {
volatile uint32_t s_last_heartbeat_ms = 0;
bool s_pending = false;
}  // namespace

void assess_at_boot() {
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    const esp_partition_t* running = esp_ota_get_running_partition();
    const bool have_state = running && esp_ota_get_state_partition(running, &st) == ESP_OK;
    const bool pending = have_state && st == ESP_OTA_IMG_PENDING_VERIFY;
    const bool invalid_present = esp_ota_get_last_invalid_partition() != nullptr;

    const String stored_ver = prefs::install_source_version();
    const BootInputs in{pending, invalid_present, prefs::install_source(),
                        stored_ver.c_str(), fw::version()};
    const BootAssessment a = assess_boot(in);
    s_pending = a.pending_verify;
    state::set_pending_verify(a.pending_verify);

    if (a.rolled_back) {
        if (a.record_in_memory) {
            RollbackMemory m = load_rollback_memory();
            rollback_record(&m, stored_ver.c_str());
            prefs::set_rollback_memory(String(m.version), m.count);
        }
        if (a.clear_install_record) prefs::set_install_source(0, String(""));
        state::set_result(Result::kRolledBack);
        Serial.printf("[Health] install of %s was rolled back\n", stored_ver.c_str());
    }
}

static volatile bool s_flash_write_event = false;

bool take_flash_write_event() {
    const bool e = s_flash_write_event;
    s_flash_write_event = false;
    return e;
}

void heartbeat() { s_last_heartbeat_ms = millis(); }

void tick() {
    if (!s_pending) return;
    const uint32_t now = millis();
#ifdef OPENSONOS_BENCH_CRASH_UNCONFIRMED
    if (now > 15000) {
        Serial.printf("[Health] %s: aborting while unconfirmed\n", kBenchCrashMarker);
        Serial.flush();
        abort();
    }
#endif
    if (!ready_to_confirm(true, WiFi.status() == WL_CONNECTED, now, now - s_last_heartbeat_ms)) return;
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
        s_pending = false;
        state::set_pending_verify(false);
        state::set_result(Result::kInstalled);
        prefs::clear_rollback_memory();   // a confirmed boot ends any earlier block
        Serial.println("[Health] image confirmed");
        s_flash_write_event = true;   // flash was just written; see bsp::rebuild_display
    }
}

RollbackMemory load_rollback_memory() {
    RollbackMemory m;
    const String v = prefs::rollback_version();
    strncpy(m.version, v.c_str(), sizeof(m.version) - 1);
    m.count = prefs::rollback_count();
    return m;
}

}  // namespace release::health
