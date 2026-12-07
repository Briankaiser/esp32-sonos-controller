#include "schedule.h"

namespace release {

bool result_is_failure(Result r) {
    switch (r) {
        case Result::kClockUnset:
        case Result::kUnreachable:
        case Result::kNotFound:
        case Result::kTlsFailed:
        case Result::kRedirectRefused:
        case Result::kManifestInvalid:
        case Result::kSignatureInvalid:
        case Result::kDigestMismatch:
        case Result::kWriteFailed:
        case Result::kMemoryWaitGaveUp:
        case Result::kDeferredBusy:
            return true;
        default:
            return false;
    }
}

static bool reached(uint32_t now, uint32_t t) { return static_cast<int32_t>(now - t) >= 0; }

void Schedule::start(uint32_t now) {
    earliest_ = now + kFirstCheckDelayMs;
    due_ = earliest_;
    failures_ = 0;
}

void Schedule::set_enabled(bool enabled, uint32_t now) {
    if (enabled == enabled_) return;
    enabled_ = enabled;
    if (!enabled) return;
    failures_ = 0;
    const uint32_t soonest = now + kEnableDelayMs;
    due_ = reached(soonest, earliest_) ? soonest : earliest_;   // the later of the two
}

bool Schedule::due(uint32_t now) const { return enabled_ && reached(now, due_); }

void Schedule::on_result(Result r, uint32_t now, uint32_t random) {
    if (result_is_failure(r)) {
        ++failures_;
        due_ = now + backoff_delay_ms(failures_);
    } else {
        failures_ = 0;
        due_ = now + next_check_delay_ms(random);
    }
}

uint32_t Schedule::remaining(uint32_t now) const {
    if (!enabled_ || reached(now, due_)) return 0;
    return due_ - now;
}

}  // namespace release
