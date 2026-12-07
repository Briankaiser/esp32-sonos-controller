#include "input_activity.h"

#include <Arduino.h>
#include <atomic>

namespace {
std::atomic<uint32_t> s_last_ms{0};
std::atomic<bool>     s_seen{false};
}  // namespace

void input_activity::note() {
    s_last_ms.store(millis(), std::memory_order_relaxed);
    s_seen.store(true, std::memory_order_relaxed);
}

uint32_t input_activity::idle_for_ms() {
    if (!s_seen.load(std::memory_order_relaxed)) return millis();
    return millis() - s_last_ms.load(std::memory_order_relaxed);
}
