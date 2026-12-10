## Why

After a software reboot the display sometimes comes up with a persistent white band at the bottom and flicker on the left edge. It reproduced on both devices (Kitchen after an online install; Bathroom on the third of three identical LAN reflashes), survives a full UI redraw, and `/screenshot` is clean, so the panel's RGB scan-out is shifted below LVGL. Only a physical power cycle cleared it. The first fix tried, power-cycling the LCD at boot, did not prevent a recurrence and is removed. The ESP-IDF RGB driver documents `esp_lcd_rgb_panel_restart()` as the way to recover a permanently shifted screen by restarting the LCD DMA at the next vsync.

## What Changes

- The round-board support package restarts the LCD DMA at a low fixed rate (every 2 s) while the UI runs, so a shifted scan-out recovers within seconds.
- Removes the boot-time LCD power cycle added earlier (never released; no benefit shown).

## Capabilities

### New Capabilities

### Modified Capabilities
- `hardware-abstraction`: the board support package SHALL recover the panel from a shifted scan-out without a power cycle.

## Impact

- `src/bsp/crowpanel_21_round/board.cpp` only; `CHANGELOG.md`.
- Reaches a private member of the vendored display library inside that one translation unit.
- `ref_rect_stub` unaffected. No network, interface or API change.
