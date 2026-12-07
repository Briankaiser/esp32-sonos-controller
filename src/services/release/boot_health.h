#pragma once

#include <stdint.h>
#include "policy.h"

// Decisions about a freshly installed image proving itself healthy, and about
// noticing, after the fact, that the bootloader rolled one back. Pure logic; the
// device layer (device/health.cpp) supplies the OTA-partition facts and acts on
// the answers.
namespace release {

constexpr uint32_t kHealthyUptimeMs   = 60u * 1000u;   // the new image must run this long
constexpr uint32_t kHeartbeatFreshMs  = 2000;           // interface task seen this recently

// The stored record of the last install: how it arrived (0 none, 1 online, 2 LAN
// signed, 3 LAN unsigned) and the version it was recorded for ("?" = unknown
// because an unsigned upload cannot name one).
struct BootInputs {
    bool        running_pending;        // the running image is awaiting confirmation
    bool        last_invalid_present;   // the bootloader invalidated an image earlier
    uint8_t     stored_source;
    const char* stored_version;
    const char* running_version;
};

struct BootAssessment {
    bool pending_verify          = false;   // the running image still has to be confirmed
    bool rolled_back             = false;   // the stored install was rolled back; we run the previous image
    bool record_in_memory        = false;   // remember that version as rolled back (online installs only)
    bool clear_install_record    = false;   // the stored install record is consumed
};

BootAssessment assess_boot(const BootInputs& in);

// True when a pending image should now be confirmed: WiFi is up, the image has
// run for kHealthyUptimeMs, and the interface task is alive.
bool ready_to_confirm(bool pending, bool wifi_connected, uint32_t uptime_ms,
                      uint32_t ms_since_interface_heartbeat);

}  // namespace release
