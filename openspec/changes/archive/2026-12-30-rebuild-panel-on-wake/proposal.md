## Why

On 2026-12-17 the Kitchen controller installed an online update while its screen was idle. When it woke, the picture was still shifted: a white band and edge flicker. Only a power cycle fixed it. The recovery added in `2026-12-10-recover-panel-scanout-shift` rebuilds the panel only after the image-confirm write. Its design named the gap: "a different runtime flash write could shift the picture too". Flash can also be written while the screen is dark, and the shift persists through idle, so the user sees a broken screen on wake with nothing left to recover it.

## What Changes

- Rebuild the panel's RGB output every time the display wakes from idle, before the backlight turns on. This covers both a touch wake and a playback-resume wake. The rebuild's half-second blank falls while the backlight is still off, so the user never sees it. Whatever shifted the picture while the screen was dark, the screen comes back aligned.
- Also rebuild after every runtime settings write and after any firmware write that ends without a reboot (a failed or aborted LAN or online update). Rebuild requests are coalesced and run on the interface task. This covers a shift that happens while the screen is on.
- Log every rebuild with its trigger (image confirm, settings write, firmware write, wake), so the next occurrence shows its cause in the serial log.
- The control path is unchanged: still direct UPnP over the LAN, with no Home Assistant or Sonos cloud involvement.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `hardware-abstraction`: the requirement "Display Recovers From A Flash-Write Scan-Out Shift" widens from the confirm write alone to every runtime flash write and every idle-to-wake transition.

## Impact

- `src/main.cpp`: the interface loop checks a widened rebuild request.
- `src/ui/screens/now_playing.cpp`: both wake paths rebuild before the backlight turns on.
- `src/services/prefs.cpp`: settings setters raise a rebuild request.
- `src/services/release/device/health.cpp`: the confirm flag becomes the shared, reason-tagged request.
- `src/services/release/device/update_sink.cpp` and the LAN OTA failure path: raise a request when a firmware write ends without a reboot.
- `src/bsp/*/board.cpp`: `rebuild_display()` logs its trigger. The reference stub stays a no-op.
- Wake latency grows by about half a second (the panel rebuild) before the backlight turns on.
