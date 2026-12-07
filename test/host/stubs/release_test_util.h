#pragma once
// Helpers shared by the release-update host tests. The "signature" is a checksum
// of the payload, standing in for ECDSA (which is injected into the code under
// test and covered separately by the Python signer tests and the device build).
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#include "services/release/manifest.h"
#include "services/release/sha256.h"

namespace rtest {

inline std::vector<uint8_t> fake_sig(const std::string& payload) {
    uint32_t h = 2166136261u;
    for (unsigned char c : payload) { h ^= c; h *= 16777619u; }
    std::vector<uint8_t> s(8);
    for (int i = 0; i < 8; ++i) s[i] = static_cast<uint8_t>((h >> ((i % 4) * 8)) ^ (i * 31));
    return s;
}

inline std::string b64(const std::vector<uint8_t>& in) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t w = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2];
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += T[(w >> 6) & 63]; out += T[w & 63];
    }
    if (i + 1 == in.size()) {
        uint32_t w = in[i] << 16;
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        uint32_t w = (in[i] << 16) | (in[i + 1] << 8);
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += T[(w >> 6) & 63]; out += '=';
    }
    return out;
}

// Accepts keys "primary" and "backup" whose "signature" matches the payload.
inline bool fake_verify(void*, const char* key_id, const uint8_t* payload, size_t plen,
                        const uint8_t* sig, size_t slen) {
    if (strcmp(key_id, "primary") != 0 && strcmp(key_id, "backup") != 0) return false;
    std::vector<uint8_t> want = fake_sig(std::string(reinterpret_cast<const char*>(payload), plen));
    return slen == want.size() && memcmp(sig, want.data(), slen) == 0;
}

inline std::string sha256_hex(const std::string& data) {
    release::Sha256 h;
    h.update(reinterpret_cast<const uint8_t*>(data.data()), data.size());
    char hex[65];
    h.final_hex(hex);
    return hex;
}

// A signed manifest document for `image`.
inline std::string make_doc(const std::string& image, const char* version = "1.3.0",
                            const char* board = "crowpanel_21_round", const char* key_id = "primary") {
    std::string payload = std::string("{\"schema\":1,\"version\":\"") + version + "\",\"board\":\"" + board +
        "\",\"url\":\"https://github.com/x/y.bin\",\"size\":" + std::to_string(image.size()) +
        ",\"sha256\":\"" + sha256_hex(image) + "\"}";
    return std::string("opensonos-manifest 1 ") + key_id + " " + b64(fake_sig(payload)) + "\n" + payload;
}

}  // namespace rtest
