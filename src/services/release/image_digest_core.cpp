#include "image_digest_core.h"
#include "sha256.h"

namespace release {

namespace {
constexpr uint8_t  kImageMagic   = 0xE9;
constexpr uint32_t kHeaderBytes  = 24;
constexpr uint32_t kSegHeader    = 8;
constexpr uint32_t kDigestBytes  = 32;
constexpr uint8_t  kMaxSegments  = 16;
}  // namespace

uint32_t app_image_length(ReadFn read, void* ctx, uint32_t max_len) {
    uint8_t h[kHeaderBytes];
    if (!read(ctx, 0, h, sizeof(h)) || h[0] != kImageMagic) return 0;
    const uint8_t nseg = h[1];
    const bool hash_appended = h[23] == 1;
    if (nseg == 0 || nseg > kMaxSegments) return 0;

    uint32_t off = kHeaderBytes;
    for (uint8_t i = 0; i < nseg; ++i) {
        uint8_t sh[kSegHeader];
        if (off + kSegHeader > max_len || !read(ctx, off, sh, sizeof(sh))) return 0;
        const uint32_t data_len = static_cast<uint32_t>(sh[4]) | (static_cast<uint32_t>(sh[5]) << 8) |
                                  (static_cast<uint32_t>(sh[6]) << 16) | (static_cast<uint32_t>(sh[7]) << 24);
        if (data_len > max_len) return 0;
        off += kSegHeader + data_len;
        if (off > max_len) return 0;
    }
    // The checksum byte is the last byte of the next 16-byte block.
    uint32_t end = (off + 16u) & ~15u;
    if (hash_appended) end += kDigestBytes;
    return end <= max_len ? end : 0;
}

bool hash_image(ReadFn read, void* ctx, uint32_t len, uint8_t* scratch, size_t scratch_len,
                void (*pace)(), char out_hex[65]) {
    if (len == 0 || !scratch || scratch_len == 0) return false;
    Sha256 sha;
    for (uint32_t off = 0; off < len;) {
        const size_t n = (len - off) < scratch_len ? (len - off) : scratch_len;
        if (!read(ctx, off, scratch, n)) return false;
        sha.update(scratch, n);
        off += static_cast<uint32_t>(n);
        if (pace) pace();
    }
    sha.final_hex(out_hex);
    return true;
}

}  // namespace release
