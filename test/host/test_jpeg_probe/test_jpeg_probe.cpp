/* JPEG progressive-marker probe unit tests — run on the host, no hardware.
 *
 * JPEGDEC renders only the first scan of a progressive JPEG, which shows as
 * streaked garbage. The probe lets the art task reject such files up front.
 */

#include <unity.h>
#include "app/sonos/jpeg_probe.h"

using namespace sonos::jpeg_probe;

void setUp()    {}
void tearDown() {}

// SOI, APP0 (16 B), then a frame header with the given marker byte.
static const uint8_t kApp0[] = {0xFF, 0xE0, 0x00, 0x10, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};

static size_t build(uint8_t* out, uint8_t sof) {
    size_t n = 0;
    out[n++] = 0xFF; out[n++] = 0xD8;
    for (uint8_t b : kApp0) out[n++] = b;
    const uint8_t sofseg[] = {0xFF, sof, 0x00, 0x0B, 8, 0x00, 0xC8, 0x00, 0xC8, 1, 1, 0x11, 0};
    for (uint8_t b : sofseg) out[n++] = b;
    return n;
}

void test_baseline_is_not_progressive() {
    uint8_t b[64]; size_t n = build(b, 0xC0);
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, n));
}

void test_extended_sequential_is_not_progressive() {
    uint8_t b[64]; size_t n = build(b, 0xC1);
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, n));
}

void test_progressive_detected() {
    uint8_t b[64]; size_t n = build(b, 0xC2);
    TEST_ASSERT_TRUE(is_progressive_jpeg(b, n));
}

void test_truncated_before_frame_header() {
    uint8_t b[64]; build(b, 0xC2);
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, 10));   // cut inside APP0
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, 2));    // SOI only
}

void test_no_frame_header_before_scan() {
    const uint8_t b[] = {0xFF, 0xD8, 0xFF, 0xDA, 0x00, 0x08, 0, 0, 0, 0, 0, 0};
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, sizeof b));
}

void test_non_jpeg_and_null() {
    const uint8_t png[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    TEST_ASSERT_FALSE(is_progressive_jpeg(png, sizeof png));
    TEST_ASSERT_FALSE(is_progressive_jpeg(nullptr, 100));
    TEST_ASSERT_FALSE(is_progressive_jpeg(png, 0));
}

void test_malformed_segment_length_does_not_loop() {
    const uint8_t b[] = {0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x00, 0xFF, 0xC2, 0, 0x0B};
    TEST_ASSERT_FALSE(is_progressive_jpeg(b, sizeof b));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_baseline_is_not_progressive);
    RUN_TEST(test_extended_sequential_is_not_progressive);
    RUN_TEST(test_progressive_detected);
    RUN_TEST(test_truncated_before_frame_header);
    RUN_TEST(test_no_frame_header_before_scan);
    RUN_TEST(test_non_jpeg_and_null);
    RUN_TEST(test_malformed_segment_length_does_not_loop);
    return UNITY_END();
}
