#include "task_stacks.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace {
struct Entry { const char* name; uint32_t size; };
constexpr size_t kMax = 16;
Entry  s_entries[kMax];
size_t s_count = 0;        // written only during single-threaded startup
}  // namespace

void task_stacks::track(const char* name, uint32_t stack_bytes) {
    if (s_count < kMax) s_entries[s_count++] = Entry{name, stack_bytes};
}

String task_stacks::json_fragment() {
    String out = "  \"task_stacks\": {";
    bool first = true;
    for (size_t i = 0; i < s_count; ++i) {
        TaskHandle_t h = xTaskGetHandle(s_entries[i].name);
        if (!h) continue;                                   // task ended or never started
        // On this port the high-water mark is in bytes.
        const uint32_t min_free = static_cast<uint32_t>(uxTaskGetStackHighWaterMark(h));
        out += first ? "\n" : ",\n";
        first = false;
        out += "    \"" + String(s_entries[i].name) + "\": {\"size\": " + String(s_entries[i].size) +
               ", \"min_free\": " + String(min_free) + "}";
    }
    out += first ? "},\n" : "\n  },\n";
    return out;
}
