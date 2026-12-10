## Context

Flash writes disable the CPU cache for tens of milliseconds. The RGB driver's interrupt code runs from flash in this toolchain, so a missed bounce-buffer refill can leave the scan-out permanently shifted. The prebuilt IDF libraries cannot be reconfigured here (no IRAM-safe ISR).

## Findings (live, on a bad display)

- Panel `reinit`, `hwreset` and `powercycle`: screen flashes, band stays. The panel is not at fault.
- DMA restart (`esp_lcd_rgb_panel_restart`, `ESP_OK` every call, every 2 s): no effect.
- Delete and rebuild the RGB panel (`esp_lcd_panel_del` + `begin()`): clears it.

## Decisions

- Rebuild once, after the confirm write, on the interface task so no LVGL flush races the framebuffer swap. `health::tick()` raises a flag; the UI loop polls it.
- The rebuild costs about half a second of blank panel, once per install.
- Reach the private panel handle with `#define private public` around the library include in `board.cpp` only. Rejected: forking the library.
- Keep the test-only debug env for validation; it is never released.

## Risks

- Only the confirm write is covered. A different runtime flash write could shift the picture too; none has been seen.
- If `begin()` fails after the delete, the panel stays black until reboot (the driver aborts on init error, which reboots).
