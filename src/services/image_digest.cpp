#include "image_digest.h"
#include "image_digest_hex.h"

#include <Arduino.h>
#include <atomic>
#include <esp_ota_ops.h>
#include <esp_partition.h>

namespace {
char s_hex[65] = {0};
std::atomic<bool> s_done{false};     // published after s_hex is fully written
bool s_tried = false;                // only the background task calls compute_once()
}

void image_digest::compute_once() {
    if (s_tried) return;
    s_tried = true;
    const esp_partition_t* running = esp_ota_get_running_partition();
    uint8_t digest[32];
    if (!running || esp_partition_get_sha256(running, digest) != ESP_OK) {
        Serial.println("[Image] could not compute the running image digest");
        return;
    }
    digest_to_hex(digest, s_hex);
    s_done.store(true, std::memory_order_release);
    Serial.printf("[Image] sha256 %s\n", s_hex);
}

const char* image_digest::hex() {
    return s_done.load(std::memory_order_acquire) ? s_hex : nullptr;
}
