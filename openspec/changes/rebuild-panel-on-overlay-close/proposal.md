## Why

The `rebuild-panel-on-wake` change rebuilds the panel after every runtime write of a stored setting. The rebuild blanks the screen for about half a second, so the settings screen goes dark in the middle of the user's interaction after every toggle, room pick or group-volume change. No shift has ever been observed from a settings write; that trigger was precautionary. The disruption is real and the benefit is hypothetical, so the rebuild should wait until the user has finished.

## What Changes

- A rebuild requested by a stored-setting write no longer runs while the settings screen, one of its pickers, or the favorites screen is open.
- When the last of those screens closes, one rebuild runs, if any setting was written while it was open.
- Setting writes made while none of those screens is open (for example a home room chosen over the web) rebuild as before.
- Wake, firmware-image confirmation and aborted-firmware-write triggers are unchanged.
- No new settings, no network traffic, no Home Assistant, no Sonos cloud/OAuth API.

## Capabilities

### New Capabilities

### Modified Capabilities
- `hardware-abstraction`: the settings-write rebuild waits until the settings and favorites screens are closed.

## Impact

- `src/main.cpp` (the point where the interface task takes a rebuild request),
  `src/services/display_recovery.h` (a way to look at the pending reason without taking it),
  `src/ui/screens/now_playing.cpp/.h` (a "modal screen open" query, reusing the check `now_playing_update` already makes).
- Archived change `2026-12-30-rebuild-panel-on-wake` is untouched; this change amends its requirement.
