#pragma once

#include <stdint.h>

// Pure decision logic for "wait until internal RAM has headroom before a secure
// fetch". Header-only so it is host-testable; tls_gate supplies the real heap
// reader and sleep.
namespace headroom {

enum class Result { kImmediate, kWaited, kGaveUp };

// Polls free_bytes() every poll_ms until it is >= min_free or max_wait_ms has
// elapsed (measured as the sum of the sleeps, which keeps it deterministic).
template <typename FreeFn, typename SleepFn>
Result wait(FreeFn free_bytes, SleepFn sleep_ms,
            uint32_t min_free, uint32_t poll_ms, uint32_t max_wait_ms) {
    if (free_bytes() >= min_free) return Result::kImmediate;
    uint32_t waited = 0;
    while (waited < max_wait_ms) {
        sleep_ms(poll_ms);
        waited += poll_ms;
        if (free_bytes() >= min_free) return Result::kWaited;
    }
    return Result::kGaveUp;
}

}  // namespace headroom
