## 1. Implementation

- [x] 1.1 Add `release/image_digest_core` (header walk + hash, host-tested) and `src/services/image_digest.h/.cpp` (device wrapper: compute once, cache, `hex()` null until ready)
- [x] 1.2 Trigger it once from the art worker's background hook (never the interface task)
- [x] 1.3 Serve `image_sha256` on `/status`
- [x] 1.4 Log it in `scripts/heap_log.py`; host tests for the image length and hash
- [x] 1.5 Document the comparison against a release manifest in `docs/fleet-update.md`
- [x] 1.6 Add an `## [Unreleased]` entry in `CHANGELOG.md`

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`); `pio test -e test_native` passes
- [x] 2.2 `openspec validate --all --strict` is clean
- [x] 2.3 (2026-12-09, rc.16 on both controllers, display fine) Hardware: `image_sha256` equals the release manifest digest after a signed LAN push and after an online pull; no display disturbance while it is computed
