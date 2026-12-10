## Context

The shift survives UI redraws, so it is in the RGB DMA stream, not the framebuffer. With a bounce buffer, a late refill (PSRAM, flash or Wi-Fi contention at boot) can leave the DMA permanently offset. The IDF driver documents `esp_lcd_rgb_panel_restart()` for exactly this; `CONFIG_LCD_RGB_RESTART_IN_VSYNC` is enabled in this toolchain but does not self-trigger on this fault.

## Decisions

- An LVGL timer (2000 ms) in `bsp::display_init()` calls `esp_lcd_rgb_panel_restart()`. LVGL timers run on the interface task, so no new task and no architecture-rule change. The call only sets a flag; the driver restarts at the next vsync.
- The panel handle is a private member of `Arduino_ESP32RGBPanel`. Access it with `#define private public` around that one include in `board.cpp`. Rejected: forking the library (maintenance), re-creating the panel ourselves (large change).
- Remove the boot-time LCD power cycle: it did not prevent recurrence.

## Risks

- The periodic restart might visibly blink. Mitigation: check on hardware; lengthen the interval or restart only on a shifted-picture trigger if it does.
- If the shift does not recover with a restart, the cause is elsewhere (panel init, timing) and this change does not fix it.
- The `private` hack depends on the library layout; guarded by a build check against the library version.
