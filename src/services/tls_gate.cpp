#include "tls_gate.h"
#include "headroom.h"

#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {
constexpr uint32_t kMinFreeInternal = 40u * 1024u;  // idle free is ~61-75 KB
constexpr uint32_t kPollMs          = 250;
constexpr uint32_t kMaxWaitMs       = 6000;

std::atomic<uint32_t> s_waited{0};
std::atomic<uint32_t> s_gave_up{0};
}

static SemaphoreHandle_t mutex() {
    static SemaphoreHandle_t m = xSemaphoreCreateMutex();  // thread-safe local static
    return m;
}

bool tls_gate::acquire(uint32_t timeout_ms, bool wait_headroom) {
    if (xSemaphoreTake(mutex(), pdMS_TO_TICKS(timeout_ms)) != pdTRUE) return false;
    if (!wait_headroom) return true;     // plain-HTTP art: only needed its turn
    // Hold the gate while waiting so fetches stay serialized.
    headroom::Result r = headroom::wait(
        [] { return (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL); },
        [](uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); },
        kMinFreeInternal, kPollMs, kMaxWaitMs);
    if (r != headroom::Result::kImmediate) s_waited.fetch_add(1, std::memory_order_relaxed);
    if (r == headroom::Result::kGaveUp) {
        s_gave_up.fetch_add(1, std::memory_order_relaxed);
        xSemaphoreGive(mutex());
        return false;
    }
    return true;
}

bool tls_gate::in_use() {
    return xSemaphoreGetMutexHolder(mutex()) != nullptr;
}

void tls_gate::release() {
    xSemaphoreGive(mutex());
}

void tls_gate::headroom_stats(unsigned& waited, unsigned& gave_up) {
    waited  = s_waited.load(std::memory_order_relaxed);
    gave_up = s_gave_up.load(std::memory_order_relaxed);
}
