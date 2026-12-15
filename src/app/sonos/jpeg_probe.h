#pragma once
#include <stddef.h>
#include <stdint.h>

// Pure JPEG header probe. No Arduino or FreeRTOS dependency, so it compiles
// under test_native. JPEGDEC decodes baseline JPEGs only; for a progressive
// file it decodes just the first (DC) scan, which renders as streaked garbage.
namespace sonos::jpeg_probe {

// True when the marker segments after SOI reach a progressive frame header
// (SOF2, 0xFFC2). False for baseline/extended (SOF0/SOF1), for a buffer that
// ends or turns malformed before any frame header, and for non-JPEG input.
bool is_progressive_jpeg(const uint8_t* data, size_t len);

}  // namespace sonos::jpeg_probe
