#pragma once

#include <atomic>
#include <stdint.h>

// A flash write (cache disabled) can leave the RGB panel's scan-out shifted: white
// band, edge flicker. Only bsp::rebuild_display() clears it. Any task may ask for a
// rebuild after a flash write; the interface task takes the request and runs it.
// Requests coalesce: the latest reason wins, and a burst yields one rebuild.
namespace display_recovery {

enum class Reason : uint8_t { kNone = 0, kConfirm, kSettings, kFirmwareWrite, kWake };

inline std::atomic<uint8_t>& pending_() {
    static std::atomic<uint8_t> p{0};
    return p;
}

// Any task. Cheap and lock-free.
inline void request(Reason r) { pending_().store(static_cast<uint8_t>(r), std::memory_order_release); }

// Interface task only. Returns the pending reason (or kNone) without clearing it.
inline Reason peek() { return static_cast<Reason>(pending_().load(std::memory_order_acquire)); }

// Interface task only. Returns the pending reason (or kNone) and clears it.
inline Reason take() { return static_cast<Reason>(pending_().exchange(0, std::memory_order_acq_rel)); }

inline const char* name(Reason r) {
    switch (r) {
        case Reason::kConfirm:       return "confirm";
        case Reason::kSettings:      return "settings";
        case Reason::kFirmwareWrite: return "firmware-write";
        case Reason::kWake:          return "wake";
        default:                     return "none";
    }
}

#ifndef NATIVE_TEST
// Interface task only. Clears any pending request, rebuilds the panel, and logs
// "[Display] rebuilt (<reason>): ok|FAILED".
void rebuild_now(Reason r);
#endif

}  // namespace display_recovery
