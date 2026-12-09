## Why

Both controllers still see internal RAM fall below 2 KB a few times a week,
always while an art or lyrics fetch overlaps with speaker events and commands
(see `docs/investigations/kitchen-art-fetch-heap-dip.md`). Secure fetches are
already serialized with each other, but nothing stops one from starting at a
moment when the rest of the system is already holding most of the free internal
RAM. Fetch cost is small on average and spikes to 16–35 KB occasionally, so the
cheapest protection is to start a secure fetch only when there is headroom.

## What Changes

- Before a secure (TLS) art or lyrics fetch starts, the device waits, for a
  bounded time, until internal free RAM is above a headroom threshold.
- If headroom does not return within the bound, that attempt is given up using
  each fetch's existing failure handling (lyrics back off and retry; art keeps
  the current image). Playback and the interface are unaffected.
- `GET /status` reports how many secure fetches waited for headroom and how many
  gave up, so the effect can be measured.
- No change to what is fetched, to the network traffic, or to anything
  user-visible when memory is plentiful. No Home Assistant, no Sonos
  cloud/OAuth API.

## Capabilities

### New Capabilities

### Modified Capabilities
- `runtime-architecture`: secure fetches also wait for internal-RAM headroom.
- `web-services`: `/status` reports headroom waits and give-ups.

## Impact

- `src/services/tls_gate.h/.cpp` (headroom wait inside the gate),
  `src/services/diag.h/.cpp` and `src/services/status.cpp` (counters),
  `scripts/heap_log.py` (log them), `CHANGELOG.md` only if user-visible.
- Callers (`src/app/sonos/art.cpp`, `src/app/lyrics/service.cpp`) already handle
  a gate that does not open; no new failure paths.
