## 1. Implementation

- [x] 1.1 `art::clear()`; `fetch_and_decode()` returns success; the art task clears on any failure and on an empty URI
- [x] 1.2 Nudge the art task from the poller when the URI is empty but art is displayed
- [x] 1.3 `now_playing_refresh_art()` hides the image and resets the accent when art is cleared
- [x] 1.4 `CHANGELOG.md` entry under `## [Unreleased]` ### Changed

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`); `pio test -e test_native` passes
- [ ] 2.2 `openspec validate --all --strict` is clean
- [ ] 2.3 Hardware: a track whose art fails (or has none) shows the placeholder, then the next track's art appears normally; capture `/screenshot` of the placeholder state
