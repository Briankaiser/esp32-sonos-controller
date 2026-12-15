#include "jpeg_probe.h"

namespace sonos::jpeg_probe {

bool is_progressive_jpeg(const uint8_t* data, size_t len) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    size_t i = 2;
    while (i + 4 <= len) {
        if (data[i] != 0xFF) return false;            // not at a marker: malformed
        uint8_t m = data[i + 1];
        if (m == 0xFF) { ++i; continue; }             // fill byte
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }  // no length
        if (m == 0xC2) return true;                   // SOF2: progressive
        if (m == 0xC0 || m == 0xC1) return false;     // SOF0/SOF1: baseline/extended
        if (m == 0xDA || m == 0xD9) return false;     // scan/EOI before any frame header
        size_t seg = ((size_t)data[i + 2] << 8) | data[i + 3];
        if (seg < 2) return false;
        i += 2 + seg;
    }
    return false;
}

}  // namespace sonos::jpeg_probe
