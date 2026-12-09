#pragma once

#include <stddef.h>
#include <stdint.h>

// Pure logic for "what image is in this flash slot": find an ESP-IDF app image's
// total length by walking its header, then SHA-256 exactly those bytes. That equals
// the SHA-256 of the .bin file that was installed (and the `sha256` in a release
// manifest). The IDF's own esp_partition_get_sha256() stops before the 32-byte
// digest the build appends, so it does not match the file.
namespace release {

// Reads `len` bytes at `offset` of the slot into `buf`.
using ReadFn = bool (*)(void* ctx, uint32_t offset, uint8_t* buf, size_t len);

// Total image length in bytes (header, segments, checksum, appended digest), or 0
// if the slot does not hold a well-formed image no longer than `max_len`.
uint32_t app_image_length(ReadFn read, void* ctx, uint32_t max_len);

// SHA-256 of the first `len` bytes as 64 lowercase hex characters + NUL. `scratch`
// is the read buffer; `pace` (optional) runs after each chunk so a caller can yield.
bool hash_image(ReadFn read, void* ctx, uint32_t len, uint8_t* scratch, size_t scratch_len,
                void (*pace)(), char out_hex[65]);

}  // namespace release
