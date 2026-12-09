#pragma once

#include <stdint.h>

// 32-byte SHA-256 digest -> 64 lowercase hex characters plus a terminating NUL.
// Header-only and pure so the host tests can cover it.
inline void digest_to_hex(const uint8_t digest[32], char out[65]) {
    static const char kHex[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        out[2 * i]     = kHex[digest[i] >> 4];
        out[2 * i + 1] = kHex[digest[i] & 0x0F];
    }
    out[64] = '\0';
}
