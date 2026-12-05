## 1. Implementation

- [x] 1.1 Disable WiFi modem power save before the initial join in `src/main.cpp`
- [x] 1.2 Report `wifi_power_save` on `/status`
- [x] 1.3 Record it in `scripts/heap_log.py`
- [x] 1.4 `CHANGELOG.md`: not user-visible, no entry

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 2.2 `openspec validate --all --strict` is clean
- [ ] 2.3 Hardware check: `/status` reports `none` on both controllers after boot and after a reconnect
- [ ] 2.4 After several days, compare dip counts, floors and allocation failures with the 2026-12-05 baseline
