## Why

About a minute after an install, the display can go to a persistent state with a white band at the bottom and flicker on the left edge. It reproduced on both devices, survives a UI redraw, and `/screenshot` is clean, so the fault is in the panel's RGB scan-out. Only a physical power cycle or a reboot cleared it, and a reboot only until the next confirm write. The flip lines up with the "image confirmed" write at about 60 s: three of three observed flips matched it, and the one boot that skipped that write stayed clean.

Live tests on a bad display ruled out every panel-side recovery: re-sending init commands, a panel hardware reset, and a full panel power cut each flashed the screen and left the band. Restarting the DMA every 2 s did nothing either. Deleting and rebuilding the ESP32's RGB panel object cleared it immediately.

## What Changes

- After the confirm write, the interface task rebuilds the panel's RGB output and repaints the screen, so a scan-out shifted by the flash write is cleared within a moment.
- The panel is blank for roughly half a second once, right after an install is confirmed.
- Adds a test-only `crowpanel_21_round_displaydebug` env with `/debug/display?op=…`, refused by `release.py`, used to find the working recovery.
- Removes the earlier boot-time LCD power cycle and the periodic DMA restart (neither helped).

## Capabilities

### New Capabilities

### Modified Capabilities
- `hardware-abstraction`: the board support package SHALL clear a scan-out shift caused by a flash write without a power cycle.

## Impact

- `src/bsp/` (contract gains `rebuild_display()`; stub is a no-op), `src/main.cpp` (polls the event), `src/services/release/device/health.{h,cpp}` (raises it), `CHANGELOG.md`, `platformio.ini`, `scripts/release.py`.
- Reaches a private member of the vendored display library in one translation unit.
- Other runtime flash writes (settings in NVS) are not covered; none has been seen to trigger the fault.
