## Context

JPEGDEC supports baseline JPEG only. For a progressive file (SOF2) it decodes just the first scan, which is DC coefficients, and the result is garbage at the decoded size. Sonos Radio art arrives as a 200x200 progressive JPEG.

## Decisions

- **Reject, do not repair.** Progressive decoding is not available in the library and a full decoder would cost internal RAM we just freed. The existing failure path already shows the placeholder.
- **Pure scan function.** `sonos::art_probe::is_progressive_jpeg(const uint8_t*, size_t)` walks the marker segments after SOI and returns true on SOF2 (0xFFC2), false on SOF0/SOF1, and false when no frame marker is found within the buffer (the decoder's own open/decode failure handling covers truncated or malformed files). It lives in `jpeg_probe.{h,cpp}` with no Arduino dependency so `test_native` compiles it.
- **Check position.** In `fetch_and_decode()` directly after the SOI check and before `openRAM`, so no decode work is wasted.
- **Not rewriting the URL.** The radio URL is a Sonos-built composite with a second query string; changing it risks breaking art that works.

## Risks

- A baseline radio image that the CDN later changes to progressive shows the placeholder, which is the intended safe degradation.
