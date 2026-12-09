#include "image_digest.h"
#include "release/image_digest_core.h"

#include <Arduino.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

namespace {
char s_hex[65] = {0};
std::atomic<bool> s_done{false};     // published after s_hex is fully written
bool s_tried = false;                // only the background task calls compute_once()

bool read_partition(void* ctx, uint32_t offset, uint8_t* buf, size_t len) {
    return esp_partition_read(static_cast<const esp_partition_t*>(ctx), offset, buf, len) == ESP_OK;
}

void pace() { vTaskDelay(1); }       // keep the hash from monopolising the core
}

void image_digest::compute_once() {
    if (s_tried) return;
    s_tried = true;
    const esp_partition_t* running = esp_ota_get_running_partition();
    const uint32_t len = running ? release::app_image_length(read_partition, (void*)running, running->size) : 0;
    constexpr size_t kChunk = 4096;
    uint8_t* scratch = static_cast<uint8_t*>(heap_caps_malloc(kChunk, MALLOC_CAP_SPIRAM));
    char hex[65];
    const bool ok = len && scratch &&
                    release::hash_image(read_partition, (void*)running, len, scratch, kChunk, pace, hex);
    heap_caps_free(scratch);
    if (!ok) {
        Serial.println("[Image] could not compute the running image digest");
        return;
    }
    memcpy(s_hex, hex, sizeof(s_hex));
    s_done.store(true, std::memory_order_release);
    Serial.printf("[Image] %u bytes, sha256 %s\n", (unsigned)len, s_hex);
}

const char* image_digest::hex() {
    return s_done.load(std::memory_order_acquire) ? s_hex : nullptr;
}
