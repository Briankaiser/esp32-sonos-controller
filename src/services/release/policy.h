#pragma once

#include <stdint.h>
#include <stddef.h>
#include "result.h"
#include "version.h"

// Pure update-policy decisions: eligibility, schedule/back-off, redirect host
// matching and rolled-back-version memory. No I/O, no clock, no randomness —
// callers pass those in, so every rule is host-testable.
namespace release {

enum class Channel : uint8_t { kProduction = 0, kPrerelease = 1 };
enum class Transport : uint8_t { kOnline = 0, kLan = 1 };

const char* channel_str(Channel c);

// A version that rolled back, and how many times. Persisted in NVS by the
// device layer; the decision logic here only reads and updates the value.
struct RollbackMemory {
    char    version[24] = {0};  // normalised (no leading 'v'); empty = none
    uint8_t count       = 0;
};

constexpr uint8_t kMaxRollbacksPerVersion = 2;

void rollback_clear(RollbackMemory* m);
// Records one more rollback of `version`; a different version restarts at 1.
void rollback_record(RollbackMemory* m, const char* version);
// True once `version` has rolled back kMaxRollbacksPerVersion times.
bool rollback_blocked(const RollbackMemory& m, const char* version);

enum class Decision : uint8_t {
    kInstall,
    kUpToDate,
    kDowngrade,
    kBoardMismatch,
    kChannelMismatch,
    kDevBuild,
    kManifestInvalid,
    kRolledBackBlocked,
};

// Maps a decision to the result string reported on /status. kInstall has no
// failure result; it maps to kNone (the install outcome is reported later).
Result decision_result(Decision d);

struct Candidate {
    const char* version;   // from the verified manifest
    const char* board;
};

// Decides whether a verified manifest may be installed over the running image.
//   Online: dev-build restriction, channel rule, rollback memory all apply.
//   Lan:    an operator chose the release, so only board and version ordering
//           apply (a development build may be replaced by a release; an equal
//           or lower release version is still refused).
Decision decide(Transport transport, const char* running_version,
                const char* running_board, Channel channel,
                const Candidate& candidate, const RollbackMemory& rollbacks);

// ── Schedule ───────────────────────────────────────────────────────────────
constexpr uint32_t kFirstCheckDelayMs   = 10u * 60u * 1000u;           // 10 min
constexpr uint32_t kCheckIntervalMs     = 24u * 60u * 60u * 1000u;     // 24 h
constexpr uint32_t kCheckJitterMs       = 2u * 60u * 60u * 1000u;      // ± 2 h
constexpr uint32_t kBackoffStartMs      = 15u * 60u * 1000u;           // 15 min
constexpr uint32_t kBackoffCapMs        = 6u * 60u * 60u * 1000u;      // 6 h

// Delay until the next check after a success: 24 h plus a uniform offset in
// [-2 h, +2 h] derived from `random` (any 32-bit random value).
uint32_t next_check_delay_ms(uint32_t random);

// Delay before the next attempt after `consecutive_failures` failed checks in a
// row (>= 1): 15 min, doubling, capped at 6 h. Zero failures returns 0.
uint32_t backoff_delay_ms(uint32_t consecutive_failures);

// ── Redirects ──────────────────────────────────────────────────────────────
constexpr int kMaxRedirects = 3;

// True if `url` is https and its host is github.com or githubusercontent.com,
// or a subdomain of either on a label boundary. Case-insensitive. A URL with
// userinfo (user@host) or an empty host is refused.
bool redirect_target_allowed(const char* url);

}  // namespace release
