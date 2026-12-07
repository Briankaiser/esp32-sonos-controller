#include "update_sink.h"

#include <Arduino.h>
#include <Update.h>

namespace release {

size_t UpdateSink::slot_size() { return ESP.getFreeSketchSpace(); }

bool UpdateSink::begin(size_t total_bytes) {
    return Update.begin(total_bytes ? total_bytes : UPDATE_SIZE_UNKNOWN);
}

bool UpdateSink::write(const uint8_t* data, size_t len) {
    return Update.write(const_cast<uint8_t*>(data), len) == len;
}

bool UpdateSink::end() { return Update.end(true); }

void UpdateSink::abort() { Update.abort(); }

}  // namespace release
