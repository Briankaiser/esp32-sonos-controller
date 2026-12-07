#pragma once

#include <stdint.h>
#include "policy.h"
#include "result.h"

// When to run the next online-update check. Pure and clock-agnostic: callers pass
// monotonic milliseconds (wrapping uint32, as millis()) and a random value.
namespace release {

constexpr uint32_t kEnableDelayMs = 60u * 1000u;   // minimum wait after Online Updates is turned on

// True for outcomes that mean "the check could not be completed" and so use the
// failure back-off; false for outcomes where the check ran and policy decided
// (up to date, downgrade refused, wrong channel/board, dev build, installed).
bool result_is_failure(Result r);

class Schedule {
public:
    // Boot at `now`: the first check is no sooner than 10 minutes later.
    void start(uint32_t now);

    // Online Updates turned on (or off). When turned on after the first-check
    // delay has already passed, the check is still not immediate: at least
    // kEnableDelayMs after the switch.
    void set_enabled(bool enabled, uint32_t now);

    bool due(uint32_t now) const;

    // Records a finished check and schedules the next one: 24 h ± 2 h after a
    // success, or the doubling back-off after consecutive failures.
    void on_result(Result r, uint32_t now, uint32_t random);

    uint32_t consecutive_failures() const { return failures_; }
    // Milliseconds until the next check (0 if due or disabled).
    uint32_t remaining(uint32_t now) const;

private:
    uint32_t earliest_ = 0;    // boot + first-check delay
    uint32_t due_      = 0;
    uint32_t failures_ = 0;
    bool     enabled_  = false;
};

}  // namespace release
