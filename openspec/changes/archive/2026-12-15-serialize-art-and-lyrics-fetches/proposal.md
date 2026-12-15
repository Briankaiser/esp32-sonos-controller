## Why

Internal RAM still falls to 1-4 KB for a moment a few times a day. Hardware data
(`docs/investigations/kitchen-art-fetch-heap-dip.md`) shows a lyrics TLS fetch costs
17-27 KB of internal RAM and a plain-HTTP art fetch about 11 KB at first read. The
existing gate serializes only TLS sessions, but on both controllers album art
arrives over plain HTTP (`art_tls` has never occurred), so the art fetch and the art
decode take no gate and routinely overlap the lyrics fetch that a track change
starts at the same moment. Dips recorded as `art_fetch+lyrics_tls` and
`art_decode+lyrics_tls` are that overlap.

## What Changes

- An album-art fetch (plain or secure) and the art decode that follows it hold the
  same gate as a lyrics fetch, so the two never run at the same time.
- Plain-HTTP art only takes its turn; it does not wait for internal-RAM headroom
  (that admission still applies to secure fetches only).
- A fetch that cannot take its turn within the existing bounded wait gives up for
  that attempt exactly as before (lyrics retry after their back-off; art keeps the
  current image).
- No change to what is fetched, no new network traffic, no Home Assistant, no Sonos
  cloud/OAuth API.

## Capabilities

### New Capabilities

### Modified Capabilities
- `runtime-architecture`: art fetch and decode no longer overlap lyrics fetches.

## Impact

- `src/services/tls_gate.h/.cpp` (headroom wait becomes optional per acquire),
  `src/app/sonos/art.cpp` (gate around fetch + decode).
- A track change may show art or lyrics a few seconds later than before, whichever
  goes second. Not user-visible otherwise; no `CHANGELOG.md` entry.
