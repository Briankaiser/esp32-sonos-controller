## 1. Implementation

- [x] 1.1 Remove the boot-time LCD power cycle from `bsp::init()`
- [x] 1.2 Add the 2 s LVGL timer that calls `esp_lcd_rgb_panel_restart()` on the panel handle
- [x] 1.3 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 1.4 Replace the CHANGELOG `[Unreleased]` Fixed entry with this behaviour

## 2. Diagnosis (test-only tooling, never released)

- [x] 2.0 Add the `crowpanel_21_round_displaydebug` env with `GET /debug/display?op=restart|reinit|hwreset|powercycle`, refused by `release.py`
- [ ] 2.0a On a live bad display, find which op (if any) recovers it; the fix then runs that op after any flash write

## 3. Verification

- [x] 3.1 `openspec validate --all --strict` is clean
- [ ] 3.2 Hardware (Bathroom, serial attached): reflash loop; if a shifted display appears, it recovers within 10 s without a power cycle; no visible flicker otherwise
