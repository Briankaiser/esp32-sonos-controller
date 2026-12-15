## 1. Implementation

- [x] 1.1 `jpeg_probe.{h,cpp}`: pure `is_progressive_jpeg()` marker scan
- [x] 1.2 `art.cpp`: reject progressive JPEGs after the SOI check, log `[Art] progressive JPEG unsupported`, return failure so the placeholder shows
- [x] 1.3 Native unit tests (baseline, progressive, truncated, no frame marker) and add the file to the `test_native` source filter
- [x] 1.4 `CHANGELOG.md` entry under `## [Unreleased]` ### Fixed

## 2. Verification

- [x] 2.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`); `pio test -e test_native` passes
- [x] 2.2 `openspec validate --all --strict` is clean
- [x] 2.3 Hardware: Bathroom on the same Sonos Radio station shows the placeholder; capture `/screenshot`
