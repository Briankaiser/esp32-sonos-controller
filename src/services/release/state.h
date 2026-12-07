#pragma once

#include <stdint.h>
#include <stddef.h>
#include "policy.h"
#include "result.h"

// In-memory online-update state: what /status reports and what the settings UI
// reads. Written by the update task (core 0) and the settings UI / LAN upload
// path, read by the web server — guarded by a mutex inside state.cpp.
namespace release {

// How the running image got onto the device.
enum class InstallSource : uint8_t { kUnknown = 0, kOnline, kLan, kLanUnsigned };

const char* install_source_str(InstallSource s);

struct Snapshot {
    bool          enabled        = false;
    Channel       channel        = Channel::kProduction;
    Result        last_result    = Result::kNone;
    bool          checked        = false;       // a check has run since boot
    uint32_t      last_check_ms  = 0;
    char          latest_version[24] = {0};
    bool          pending_verify = false;
    InstallSource install_source = InstallSource::kUnknown;
};

// Renders the `online_update` object for /status, including its trailing comma
// so it can be spliced before the next field:
//   "online_update": { ... },
// `now_ms` is the current uptime in ms (for last_check_age_s). Returns the
// number of characters the full text needs (snprintf semantics); the output is
// truncated and NUL-terminated if it does not fit in `cap`.
size_t write_status_json(const Snapshot& s, uint32_t now_ms, char* buf, size_t cap);

namespace state {

// Call once at boot. The stored install source is trusted only if it was
// recorded for the image that is running now (a USB flash invalidates it).
void init(bool enabled, Channel channel, InstallSource stored_source,
          const char* stored_source_version, const char* running_version);

void set_enabled(bool on);
void set_channel(Channel c);
void record_check(Result r, uint32_t now_ms);   // a check finished with result r
void set_result(Result r);                       // result without a check (e.g. rollback at boot)
void set_latest_version(const char* v);
void set_pending_verify(bool pending);
void set_install_source(InstallSource s);

Snapshot snapshot();

}  // namespace state
}  // namespace release
