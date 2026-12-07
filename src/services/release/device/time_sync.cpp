#include "time_sync.h"

#include <Arduino.h>
#include <atomic>
#include <time.h>

namespace release {
namespace time_sync {

static std::atomic<bool> s_started{false};

void begin() {
    if (s_started.exchange(true)) return;
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    Serial.println("[Time] SNTP started");
}

bool is_set() {
    // Anything before late 2023 means the RTC has not been set yet.
    return time(nullptr) > 1700000000;
}

}  // namespace time_sync
}  // namespace release
