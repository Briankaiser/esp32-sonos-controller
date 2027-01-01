## 1. Implementation

- [x] 1.1 Add `display_recovery::peek()` (read the pending reason without clearing it) with a host test
- [x] 1.2 Add `screens::now_playing_modal_open()` (UI task), reusing the visible-`lv_layer_top()`-child check
- [x] 1.3 In the interface loop, leave a pending `kSettings` request in place while a modal is open; take and run it once none is
- [x] 1.4 Add an `## [Unreleased]` entry in `CHANGELOG.md` (the settings screen no longer blanks after each change)

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 2.2 `openspec validate --all --strict` is clean
- [x] 2.3 Hardware check: toggling several settings keeps the screen lit and aligned; one `[Display] rebuilt (settings)` line appears when the screen closes
- [ ] 2.4 Hardware check: a settings visit with no changes logs no rebuild; a favorites visit with no changes logs none
- [ ] 2.5 Hardware check: a home-room change made over the web still rebuilds immediately
