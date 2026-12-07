#pragma once

// Wall-clock time for certificate validation. Started only while Online Updates
// is on, so a device with the feature off makes no new outbound traffic.
namespace release {
namespace time_sync {

void begin();        // idempotent: starts SNTP once
bool is_set();       // the clock has been synchronised since boot

}  // namespace time_sync
}  // namespace release
