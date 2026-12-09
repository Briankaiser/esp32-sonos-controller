## 1. Implementation

- [x] 1.1 Add the headroom wait to `tls_gate` (40 KB threshold, 250 ms poll, 6 s bound; gate stays held while waiting)
- [x] 1.2 Count waited / gave-up in `diag` and serve them on `/status`
- [x] 1.3 Log the counters in `scripts/heap_log.py` and show them in the report
- [x] 1.4 Add a host test for the wait decision (immediate, waits then starts, gives up)
- [x] 1.5 Add an `## [Unreleased]` entry in `CHANGELOG.md` only if the behavior is user-visible (not user-visible; no entry)

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 2.2 `openspec validate --all --strict` is clean
- [x] 2.3 Hardware check on both controllers: fetches still succeed at idle, counters present on `/status` (2026-12-09: counters present on both; lyrics, art and every online update check passed through the gate and succeeded with no added delay; the "memory low" and "stays low" scenarios were never triggered on hardware and are covered by the host tests `test_headroom`)
- [x] 2.4 After several days, compare dip counts and floors with the 2026-11-30 baseline in the investigation doc (2026-12-09: ~3 days on both controllers, `waited` and `gave_up` stayed 0, so the wait never fired; dips continued (Bathroom floor 1,088 B, Kitchen 288 B) because they come from a fetch's own spike, not from starting while memory was already low. Kept: correct, harmless, no measurable effect on dips)
