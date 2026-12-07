#include "policy.h"

#include <string.h>

namespace release {

const char* channel_str(Channel c) {
    return c == Channel::kPrerelease ? "prerelease" : "production";
}

// ── Rollback memory ────────────────────────────────────────────────────────

static void copy_version(char* dst, size_t cap, const char* v) {
    if (*v == 'v') ++v;
    strncpy(dst, v, cap - 1);
    dst[cap - 1] = '\0';
}

void rollback_clear(RollbackMemory* m) {
    m->version[0] = '\0';
    m->count = 0;
}

void rollback_record(RollbackMemory* m, const char* version) {
    char norm[sizeof(m->version)];
    copy_version(norm, sizeof(norm), version);
    if (strcmp(m->version, norm) == 0) {
        if (m->count < 255) ++m->count;
    } else {
        memcpy(m->version, norm, sizeof(norm));
        m->count = 1;
    }
}

bool rollback_blocked(const RollbackMemory& m, const char* version) {
    char norm[sizeof(m.version)];
    copy_version(norm, sizeof(norm), version);
    return m.count >= kMaxRollbacksPerVersion && strcmp(m.version, norm) == 0;
}

// ── Eligibility ────────────────────────────────────────────────────────────

Result decision_result(Decision d) {
    switch (d) {
        case Decision::kInstall:            return Result::kNone;
        case Decision::kUpToDate:           return Result::kUpToDate;
        case Decision::kDowngrade:          return Result::kDowngradeRefused;
        case Decision::kBoardMismatch:      return Result::kBoardMismatch;
        case Decision::kChannelMismatch:    return Result::kChannelMismatch;
        case Decision::kDevBuild:           return Result::kDevBuild;
        case Decision::kManifestInvalid:    return Result::kManifestInvalid;
        case Decision::kRolledBackBlocked:  return Result::kRolledBack;
    }
    return Result::kNone;
}

Decision decide(Transport transport, const char* running_version,
                const char* running_board, Channel channel,
                const Candidate& candidate, const RollbackMemory& rollbacks) {
    Version cand;
    if (!candidate.version || !parse_version(candidate.version, &cand)) {
        return Decision::kManifestInvalid;
    }
    if (!candidate.board || strcmp(candidate.board, running_board) != 0) {
        return Decision::kBoardMismatch;
    }

    Version run;
    const bool running_is_release = parse_version(running_version, &run);

    if (transport == Transport::kOnline) {
        if (!running_is_release) return Decision::kDevBuild;
        if (channel == Channel::kProduction && is_prerelease(cand)) {
            return Decision::kChannelMismatch;
        }
    }

    if (running_is_release) {
        const int cmp = compare_versions(cand, run);
        if (cmp == 0) return Decision::kUpToDate;
        if (cmp < 0) return Decision::kDowngrade;
    }

    if (transport == Transport::kOnline && rollback_blocked(rollbacks, candidate.version)) {
        return Decision::kRolledBackBlocked;
    }
    return Decision::kInstall;
}

// ── Schedule ───────────────────────────────────────────────────────────────

uint32_t next_check_delay_ms(uint32_t random) {
    const uint32_t span = 2u * kCheckJitterMs + 1u;           // [-J, +J] inclusive
    const uint32_t offset = random % span;                      // [0, 2J]
    return kCheckIntervalMs - kCheckJitterMs + offset;
}

uint32_t backoff_delay_ms(uint32_t consecutive_failures) {
    if (consecutive_failures == 0) return 0;
    uint32_t delay = kBackoffStartMs;
    for (uint32_t i = 1; i < consecutive_failures; ++i) {
        if (delay >= kBackoffCapMs / 2u + 1u) { delay = kBackoffCapMs; break; }
        delay *= 2u;
    }
    return delay > kBackoffCapMs ? kBackoffCapMs : delay;
}

// ── Redirects ──────────────────────────────────────────────────────────────

static char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

// True if host == domain, or host ends with "." + domain (label boundary).
static bool host_in_domain(const char* host, size_t hlen, const char* domain) {
    const size_t dlen = strlen(domain);
    if (hlen < dlen) return false;
    for (size_t i = 0; i < dlen; ++i) {
        if (lower(host[hlen - dlen + i]) != domain[i]) return false;
    }
    if (hlen == dlen) return true;
    return host[hlen - dlen - 1] == '.';
}

// Hostname shape: dot-separated labels of [A-Za-z0-9-], none empty, none
// starting or ending with '-'.
static bool host_well_formed(const char* host, size_t hlen) {
    size_t label_len = 0;
    for (size_t i = 0; i < hlen; ++i) {
        const char c = host[i];
        if (c == '.') {
            if (label_len == 0 || host[i - 1] == '-') return false;
            label_len = 0;
            continue;
        }
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-';
        if (!ok) return false;
        if (label_len == 0 && c == '-') return false;
        ++label_len;
    }
    return label_len != 0 && host[hlen - 1] != '-';
}

bool redirect_target_allowed(const char* url) {
    static const char kScheme[] = "https://";
    if (!url) return false;
    for (size_t i = 0; i < sizeof(kScheme) - 1; ++i) {
        if (lower(url[i]) != kScheme[i]) return false;
    }
    const char* host = url + (sizeof(kScheme) - 1);
    size_t hlen = 0;
    while (host[hlen] && host[hlen] != '/' && host[hlen] != ':' &&
           host[hlen] != '?' && host[hlen] != '#') {
        if (host[hlen] == '@') return false;                    // userinfo
        ++hlen;
    }
    if (hlen == 0 || !host_well_formed(host, hlen)) return false;
    return host_in_domain(host, hlen, "github.com") ||
           host_in_domain(host, hlen, "githubusercontent.com");
}

}  // namespace release
