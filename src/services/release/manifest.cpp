#include "manifest.h"

#include <string.h>
#include "version.h"

namespace release {

// ── base64 ─────────────────────────────────────────────────────────────────

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int base64_decode(const char* in, size_t in_len, uint8_t* out, size_t cap) {
    if (in_len == 0 || (in_len % 4) != 0) return -1;
    size_t o = 0;
    for (size_t i = 0; i < in_len; i += 4) {
        int v[4];
        int pad = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = in[i + k];
            if (c == '=') {
                // Padding only in the last two positions of the last quantum.
                if (i + 4 != in_len || k < 2) return -1;
                v[k] = 0;
                ++pad;
            } else {
                if (pad) return -1;                 // data after padding
                v[k] = b64_val(c);
                if (v[k] < 0) return -1;
            }
        }
        const size_t n = static_cast<size_t>(3 - pad);
        if (o + n > cap) return -1;
        const uint32_t w = (static_cast<uint32_t>(v[0]) << 18) | (static_cast<uint32_t>(v[1]) << 12) |
                           (static_cast<uint32_t>(v[2]) << 6) | static_cast<uint32_t>(v[3]);
        out[o++] = static_cast<uint8_t>(w >> 16);
        if (n > 1) out[o++] = static_cast<uint8_t>(w >> 8);
        if (n > 2) out[o++] = static_cast<uint8_t>(w);
    }
    return static_cast<int>(o);
}

// ── flat JSON ──────────────────────────────────────────────────────────────

namespace {

struct Cursor {
    const char* p;
    const char* end;
};

void skip_ws(Cursor* c) {
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\n' || *c->p == '\r')) ++c->p;
}

bool expect(Cursor* c, char ch) {
    skip_ws(c);
    if (c->p >= c->end || *c->p != ch) return false;
    ++c->p;
    return true;
}

// String with no escapes and no control characters.
bool read_string(Cursor* c, char* out, size_t cap) {
    if (!expect(c, '"')) return false;
    size_t n = 0;
    while (c->p < c->end && *c->p != '"') {
        const unsigned char ch = static_cast<unsigned char>(*c->p);
        if (ch == '\\' || ch < 0x20) return false;
        if (n + 1 >= cap) return false;
        out[n++] = *c->p++;
    }
    if (c->p >= c->end) return false;
    ++c->p;  // closing quote
    out[n] = '\0';
    return true;
}

bool read_uint(Cursor* c, uint32_t* out) {
    skip_ws(c);
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') return false;
    if (*c->p == '0' && c->p + 1 < c->end && c->p[1] >= '0' && c->p[1] <= '9') return false;
    uint64_t v = 0;
    int digits = 0;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        v = v * 10 + static_cast<uint64_t>(*c->p - '0');
        if (++digits > 10 || v > 0xFFFFFFFFull) return false;
        ++c->p;
    }
    *out = static_cast<uint32_t>(v);
    return true;
}

struct Fields {
    bool have_schema = false, have_version = false, have_board = false;
    bool have_url = false, have_size = false, have_sha = false;
    uint32_t schema = 0;
    Manifest m;
};

bool parse_payload(const char* json, size_t len, Fields* f) {
    Cursor c{json, json + len};
    if (!expect(&c, '{')) return false;
    skip_ws(&c);
    if (c.p < c.end && *c.p == '}') return false;           // empty object
    for (;;) {
        char key[24];
        if (!read_string(&c, key, sizeof(key))) return false;
        if (!expect(&c, ':')) return false;
        skip_ws(&c);
        const bool is_str = c.p < c.end && *c.p == '"';
        if (strcmp(key, "schema") == 0) {
            if (f->have_schema || is_str || !read_uint(&c, &f->schema)) return false;
            f->have_schema = true;
        } else if (strcmp(key, "size") == 0) {
            if (f->have_size || is_str || !read_uint(&c, &f->m.size)) return false;
            f->have_size = true;
        } else if (strcmp(key, "version") == 0) {
            if (f->have_version || !read_string(&c, f->m.version, sizeof(f->m.version))) return false;
            f->have_version = true;
        } else if (strcmp(key, "board") == 0) {
            if (f->have_board || !read_string(&c, f->m.board, sizeof(f->m.board))) return false;
            f->have_board = true;
        } else if (strcmp(key, "url") == 0) {
            if (f->have_url || !read_string(&c, f->m.url, sizeof(f->m.url))) return false;
            f->have_url = true;
        } else if (strcmp(key, "sha256") == 0) {
            if (f->have_sha || !read_string(&c, f->m.sha256, sizeof(f->m.sha256))) return false;
            f->have_sha = true;
        } else {
            // Unknown key: tolerated for forward compatibility, but its value must
            // still be a plain string or integer.
            uint32_t n;
            if (is_str) {
                // Skip an arbitrarily long string without storing it.
                ++c.p;
                while (c.p < c.end && *c.p != '"') {
                    if (*c.p == '\\' || static_cast<unsigned char>(*c.p) < 0x20) return false;
                    ++c.p;
                }
                if (c.p >= c.end) return false;
                ++c.p;
            } else if (!read_uint(&c, &n)) {
                return false;
            }
        }
        skip_ws(&c);
        if (c.p >= c.end) return false;
        if (*c.p == ',') { ++c.p; continue; }
        if (*c.p == '}') { ++c.p; break; }
        return false;
    }
    skip_ws(&c);
    return c.p == c.end;                                    // nothing after '}'
}

bool is_lower_hex64(const char* s) {
    if (strlen(s) != 64) return false;
    for (int i = 0; i < 64; ++i) {
        const char ch = s[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
    }
    return true;
}

bool key_id_valid(const char* s, size_t n) {
    if (n == 0 || n > 16) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = s[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c == '-' && i > 0);
        if (!ok) return false;
    }
    return true;
}

}  // namespace

// ── signed document ────────────────────────────────────────────────────────

Result parse_signed(const uint8_t* doc, size_t len, VerifyFn verify, void* ctx,
                    Manifest* out) {
    if (!doc || !verify || !out || len == 0 || len > kMaxManifestBytes) {
        return Result::kManifestInvalid;
    }
    const char* d = reinterpret_cast<const char*>(doc);
    const char* nl = static_cast<const char*>(memchr(d, '\n', len));
    if (!nl) return Result::kManifestInvalid;

    // Header: "opensonos-manifest 1 <key_id> <base64>"
    static const char kMagic[] = "opensonos-manifest 1 ";
    const size_t magic_len = sizeof(kMagic) - 1;
    const size_t header_len = static_cast<size_t>(nl - d);
    if (header_len <= magic_len || memcmp(d, kMagic, magic_len) != 0) return Result::kManifestInvalid;

    const char* kid = d + magic_len;
    const char* sp = static_cast<const char*>(memchr(kid, ' ', header_len - magic_len));
    if (!sp) return Result::kManifestInvalid;
    const size_t kid_len = static_cast<size_t>(sp - kid);
    if (!key_id_valid(kid, kid_len)) return Result::kManifestInvalid;
    char key_id[17];
    memcpy(key_id, kid, kid_len);
    key_id[kid_len] = '\0';

    const char* b64 = sp + 1;
    const size_t b64_len = static_cast<size_t>(nl - b64);
    uint8_t sig[kMaxSignatureBytes];
    const int sig_len = base64_decode(b64, b64_len, sig, sizeof(sig));
    if (sig_len <= 0) return Result::kManifestInvalid;

    // Payload = everything after the first newline, byte for byte.
    const uint8_t* payload = reinterpret_cast<const uint8_t*>(nl + 1);
    const size_t payload_len = len - header_len - 1;
    if (payload_len == 0) return Result::kManifestInvalid;

    if (!verify(ctx, key_id, payload, payload_len, sig, static_cast<size_t>(sig_len))) {
        return Result::kSignatureInvalid;                   // before parsing the payload
    }

    Fields f;
    memset(&f.m, 0, sizeof(f.m));
    if (!parse_payload(reinterpret_cast<const char*>(payload), payload_len, &f)) return Result::kManifestInvalid;
    if (!(f.have_schema && f.have_version && f.have_board && f.have_url && f.have_size && f.have_sha)) {
        return Result::kManifestInvalid;
    }
    if (f.schema != static_cast<uint32_t>(kManifestSchema)) return Result::kManifestInvalid;
    Version v;
    if (!parse_version(f.m.version, &v)) return Result::kManifestInvalid;
    if (f.m.board[0] == '\0') return Result::kManifestInvalid;
    if (strncmp(f.m.url, "https://", 8) != 0) return Result::kManifestInvalid;
    {
        const char h = f.m.url[8];                           // host must not be empty
        if (h == '\0' || h == '/' || h == '?' || h == '#' || h == ':' || h == '@') return Result::kManifestInvalid;
    }
    if (f.m.size == 0) return Result::kManifestInvalid;
    if (!is_lower_hex64(f.m.sha256)) return Result::kManifestInvalid;

    *out = f.m;
    return Result::kNone;
}

}  // namespace release
