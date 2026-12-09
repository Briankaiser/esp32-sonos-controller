#pragma once

#include <stdint.h>

// One heavy network fetch at a time across art and lyrics. A lyrics fetch costs
// 17-27 KB of internal RAM and an art fetch ~11 KB (plus the decode after it), so
// overlapping them takes the internal heap to a few KB. The gate covers TLS fetches
// and plain-HTTP art alike; art holds it from the start of the fetch through the
// decode. Online-update work takes it too.
namespace tls_gate {

// wait_headroom: also wait (bounded) for internal-RAM headroom once the gate is
// held. Secure fetches want that; a plain-HTTP art fetch only needs its turn.
bool acquire(uint32_t timeout_ms, bool wait_headroom = true);
void release();

// True while some secure fetch holds the gate (non-blocking).
bool in_use();

// Secure fetches wait (bounded) for internal-RAM headroom inside acquire();
// counts since boot for /status.
void headroom_stats(unsigned& waited, unsigned& gave_up);

class Guard {
public:
    // engage=false makes the guard a no-op.
    explicit Guard(bool engage, uint32_t timeout_ms = 30000, bool wait_headroom = true)
        : held_(engage && acquire(timeout_ms, wait_headroom)), engaged_(engage) {}
    ~Guard() { if (held_) release(); }
    bool ok() const { return !engaged_ || held_; }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
private:
    bool held_;
    bool engaged_;
};

}  // namespace tls_gate
