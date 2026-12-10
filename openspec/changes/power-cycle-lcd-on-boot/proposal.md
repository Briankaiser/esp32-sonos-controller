## Why

After an online-update software reboot, Kitchen showed a persistent white band at the bottom and flicker on the left edge. `/screenshot` was clean, so the fault is below LVGL, in the panel's scan-out. Only a physical power cycle cleared it. A software reboot leaves the LCD powered and the PCF8574 expander latched, so the panel does not restart from the same state as a cold boot.

## What Changes

- At every boot, the round-board support package powers the LCD off through the expander, waits for it to discharge, powers it on and lets it settle, before the existing reset pulse and panel initialisation.
- The backlight stays off throughout (it already stays off until the first frame).
- Boot logs one line saying the LCD power cycle ran.
- Costs roughly 0.3 s of boot time.

## Capabilities

### New Capabilities

### Modified Capabilities
- `hardware-abstraction`: the board support package SHALL bring the panel up from a power-cycled state on every boot, not only after a cold power-on.

## Impact

- `src/bsp/crowpanel_21_round/board.cpp` (`bsp::init`), `CHANGELOG.md`.
- No interface, network or API change. `ref_rect_stub` is unaffected.
- Cannot be proven from software: intermittent fault, verified by repeated reboots on Kitchen.
