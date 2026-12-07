#include "update_sink.h"

#include <Arduino.h>
#include <Update.h>

#include "../install_lock.h"

namespace release {

size_t UpdateSink::slot_size() { return ESP.getFreeSketchSpace(); }

void UpdateSink::unlock() {
    if (held_) { install_lock::release(); held_ = false; }
}

bool UpdateSink::begin(size_t total_bytes) {
    // Online and LAN installs share the inactive slot and the Update object:
    // only one may be in flight.
    if (!install_lock::try_acquire()) return false;
    held_ = true;
    if (!Update.begin(total_bytes ? total_bytes : UPDATE_SIZE_UNKNOWN)) { unlock(); return false; }
    return true;
}

bool UpdateSink::write(const uint8_t* data, size_t len) {
    return Update.write(const_cast<uint8_t*>(data), len) == len;
}

bool UpdateSink::end() {
    const bool ok = Update.end(true);
    unlock();
    return ok;
}

void UpdateSink::abort() {
    if (held_) Update.abort();
    unlock();
}

}  // namespace release
