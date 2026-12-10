## 1. Implementation

- [x] 1.1 In `bsp::init()` power-cycle the LCD (P3 low, 200 ms, high) before the reset pulse; log one line
- [x] 1.2 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 1.3 Add a `## [Unreleased]` entry under Fixed in `CHANGELOG.md`

## 2. Verification

- [x] 2.1 `openspec validate --all --strict` is clean
- [ ] 2.2 Hardware (Kitchen only, 0.1.1-rc.2): about 10 software reboots and a few online installs; user confirms no distortion each time
