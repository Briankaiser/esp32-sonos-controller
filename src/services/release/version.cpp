#include "version.h"

namespace release {

namespace {

// Parses an unsigned decimal with no sign, no leading zeros (except "0") and a
// bounded length. Advances *p past the digits.
bool parse_uint(const char** p, uint32_t* out) {
    const char* s = *p;
    if (*s < '0' || *s > '9') return false;
    if (*s == '0' && s[1] >= '0' && s[1] <= '9') return false;  // leading zero
    uint64_t v = 0;
    int digits = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + static_cast<uint64_t>(*s - '0');
        if (++digits > 9) return false;
        ++s;
    }
    *out = static_cast<uint32_t>(v);
    *p = s;
    return true;
}

}  // namespace

bool parse_version(const char* s, Version* out) {
    if (!s || !out) return false;
    if (*s == 'v') ++s;
    Version v;
    if (!parse_uint(&s, &v.major) || *s++ != '.') return false;
    if (!parse_uint(&s, &v.minor) || *s++ != '.') return false;
    if (!parse_uint(&s, &v.patch)) return false;
    if (*s == '-') {
        if (s[1] != 'r' || s[2] != 'c' || s[3] != '.') return false;
        s += 4;
        uint32_t n;
        if (!parse_uint(&s, &n)) return false;
        v.rc = static_cast<int32_t>(n);
    }
    if (*s != '\0') return false;
    *out = v;
    return true;
}

int compare_versions(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major < b.major ? -1 : 1;
    if (a.minor != b.minor) return a.minor < b.minor ? -1 : 1;
    if (a.patch != b.patch) return a.patch < b.patch ? -1 : 1;
    if (a.rc == b.rc) return 0;
    if (a.rc < 0) return 1;    // a is the release, b a candidate of it
    if (b.rc < 0) return -1;
    return a.rc < b.rc ? -1 : 1;
}

}  // namespace release
