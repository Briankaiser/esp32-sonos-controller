## Why

Internal RAM still falls below 1 KB for a moment a few times a day on both
controllers, always while an art fetch overlaps with speaker events
(`docs/investigations/kitchen-art-fetch-heap-dip.md`). The WiFi driver can hold
up to 32 receive buffers of about 1.6 KB each in internal RAM. The radio
currently runs in modem power save, in which the access point holds frames and
releases them in bursts at each beacon — exactly the pattern that fills those
buffers at once. The controllers are mains-powered, so power save buys nothing.

## What Changes

- The device keeps its WiFi radio fully awake (no modem power save) for as long
  as it runs, including after reconnects and roams.
- `GET /status` reports the active WiFi power-save mode so the setting can be
  verified on a running device.
- No Home Assistant, no Sonos cloud/OAuth API, no new network traffic.

## Capabilities

### New Capabilities

### Modified Capabilities
- `web-services`: radio stays awake; `/status` reports the power-save mode.

## Impact

- `src/main.cpp` (set before the WiFi join), `src/services/status.cpp` (report),
  `scripts/heap_log.py` (log). Slightly higher idle power draw; lower latency.
