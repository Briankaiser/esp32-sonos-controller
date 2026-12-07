#pragma once

#include <stdint.h>
#include <stddef.h>

// Release version parsing and ordering (spec: release-update, "Version Ordering
// And Downgrade Protection"). Pure logic, host-testable.
//
// A release version is exactly MAJOR.MINOR.PATCH or MAJOR.MINOR.PATCH-rc.N,
// optionally preceded by one leading 'v'. Anything else — a `git describe`
// with a commit-distance suffix, "-dirty", a bare hash, "unknown" — is not a
// release version, which makes the running build a development build.
namespace release {

struct Version {
    uint32_t major = 0;
    uint32_t minor = 0;
    uint32_t patch = 0;
    int32_t  rc    = -1;   // -1 = production release; >=0 = release candidate N
};

// Returns true and fills *out when s is a release version.
bool parse_version(const char* s, Version* out);

// <0, 0, >0 like strcmp. A release candidate orders below its release and above
// every earlier version: 1.2.9 < 1.3.0-rc.1 < 1.3.0-rc.2 < 1.3.0.
int compare_versions(const Version& a, const Version& b);

inline bool is_prerelease(const Version& v) { return v.rc >= 0; }

}  // namespace release
