## 1. Implementation

- [x] 1.1 `tls_gate::acquire()` / `Guard` gain an optional headroom wait (default on)
- [x] 1.2 `art.cpp` takes the gate around the whole fetch + decode (plain art without the headroom wait); remove the gate from inside the fetch helper
- [x] 1.3 `CHANGELOG.md`: not user-visible, no entry

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`); `pio test -e test_native` passes
- [ ] 2.2 `openspec validate --all --strict` is clean
- [ ] 2.3 Hardware: on a track change art and lyrics both still load, one after the other
- [ ] 2.4 After a couple of days on both controllers, no `heap_dips[].active` entry combines an art flag (`art_fetch`, `art_tls`, `art_decode`) with `lyrics_tls`; compare dip counts and floors with the 2026-12-09 baseline in the investigation doc
