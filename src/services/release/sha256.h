#pragma once

#include <stdint.h>
#include <stddef.h>

// Small incremental SHA-256 (FIPS 180-4). Pure C++, used by the installer on
// both the device and the host tests, so the digest logic has one implementation.
namespace release {

class Sha256 {
public:
    Sha256() { reset(); }
    void reset();
    void update(const uint8_t* data, size_t len);
    // Writes the 32-byte digest. The object must be reset() before reuse.
    void final(uint8_t out[32]);
    // Lowercase hex (64 chars + NUL) of the digest.
    void final_hex(char out[65]);

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint8_t  buf_[64];
    size_t   buf_len_;
    uint64_t total_;
};

}  // namespace release
