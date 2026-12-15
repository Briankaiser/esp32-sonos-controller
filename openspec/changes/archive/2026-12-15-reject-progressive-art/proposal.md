## Why

Sonos Radio stations serve cover art through an imgix URL that returns a progressive JPEG. The decoder (JPEGDEC) only decodes the first, DC-only scan of a progressive file, so the art renders as horizontal-streak garbage instead of a picture. Observed on the Bathroom device on a radio station (200x200 progressive JPEG). `/screenshot` shows the corruption, so it is in the decoded pixels, not the panel scan-out.

## What Changes

- Before decoding, the art task scans the JPEG header for a progressive frame marker (SOF2). A progressive JPEG is treated as an art failure: it is not decoded, and the placeholder is shown (the behaviour added by `show-placeholder-on-art-failure`).
- The marker scan is a pure function in its own file with host unit tests (baseline, progressive, truncated, no frame marker).
- A log line `[Art] progressive JPEG unsupported` records the rejection.
- `CHANGELOG.md` `[Unreleased]` gets a Fixed entry.

## Capabilities

### New Capabilities

### Modified Capabilities
- `album-art`: the "Non-Image Art Responses Are Rejected Without Decoding" requirement is extended to cover JPEG files the decoder cannot render correctly (progressive).

## Impact

- `src/app/sonos/art.cpp` (one check after the SOI check), new `src/app/sonos/jpeg_probe.{h,cpp}`, a native test, `platformio.ini` `test_native` source filter, `CHANGELOG.md`.
- Radio stations with progressive art show the placeholder rather than a decoded picture. Rewriting the art URL to request baseline output is out of scope.
