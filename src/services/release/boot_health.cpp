#include "boot_health.h"

#include <string.h>

namespace release {

static bool same_version(const char* a, const char* b) {
    if (*a == 'v') ++a;
    if (*b == 'v') ++b;
    return strcmp(a, b) == 0;
}

BootAssessment assess_boot(const BootInputs& in) {
    BootAssessment out;
    out.pending_verify = in.running_pending;

    const bool have_record = in.stored_version && in.stored_version[0] != '\0';
    if (!have_record || in.running_pending || !in.last_invalid_present) return out;

    // The bootloader invalidated an image and we are running the one before it.
    // Our stored install record names the image that was just installed; if that
    // is not what is running now, the install was rolled back.
    const bool unknown_version = strcmp(in.stored_version, "?") == 0;
    if (unknown_version || !same_version(in.stored_version, in.running_version)) {
        out.rolled_back = true;
        out.clear_install_record = true;
        // Only an unattended (online) install is held against its version; a LAN
        // install was an operator's choice and never blocks future updates.
        out.record_in_memory = in.stored_source == 1 && !unknown_version;
    }
    return out;
}

bool ready_to_confirm(bool pending, bool wifi_connected, uint32_t uptime_ms,
                      uint32_t ms_since_interface_heartbeat) {
    return pending && wifi_connected && uptime_ms >= kHealthyUptimeMs &&
           ms_since_interface_heartbeat < kHeartbeatFreshMs;
}

}  // namespace release
