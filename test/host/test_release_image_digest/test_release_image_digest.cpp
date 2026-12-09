/* Locating and hashing an installed app image — host, no hardware. */
#include <unity.h>
#include <string.h>
#include <vector>
#include "services/release/image_digest_core.h"
#include "services/release/sha256.h"

using namespace release;

void setUp() {}
void tearDown() {}

static bool rd(void* ctx, uint32_t off, uint8_t* buf, size_t n) {
    const auto* v = static_cast<const std::vector<uint8_t>*>(ctx);
    if (off + n > v->size()) return false;
    memcpy(buf, v->data() + off, n);
    return true;
}

// header(24) + segments + padding/checksum to a 16-byte block + optional 32-byte digest.
static std::vector<uint8_t> make_image(std::initializer_list<uint32_t> seg_lens, bool appended) {
    std::vector<uint8_t> v(24, 0);
    v[0] = 0xE9; v[1] = (uint8_t)seg_lens.size(); v[23] = appended ? 1 : 0;
    for (uint32_t n : seg_lens) {
        uint8_t sh[8] = {0, 0, 0, 0x3F, (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24)};
        v.insert(v.end(), sh, sh + 8);
        v.insert(v.end(), n, 0x5A);
    }
    const size_t end = (v.size() + 16) & ~size_t(15);
    v.resize(end, 0);
    if (appended) v.insert(v.end(), 32, 0xD1);
    return v;
}

void test_length_with_appended_digest() {
    auto img = make_image({100, 37}, true);
    TEST_ASSERT_EQUAL_UINT32(img.size(), app_image_length(rd, &img, 1 << 20));
}

void test_length_without_appended_digest() {
    auto img = make_image({100, 37}, false);
    TEST_ASSERT_EQUAL_UINT32(img.size(), app_image_length(rd, &img, 1 << 20));
}

void test_length_covers_every_alignment() {
    for (uint32_t n = 1; n <= 40; ++n) {
        auto img = make_image({n}, true);
        TEST_ASSERT_EQUAL_UINT32(img.size(), app_image_length(rd, &img, 1 << 20));
    }
}

void test_rejects_bad_magic_and_overrun() {
    auto img = make_image({100}, true);
    img[0] = 0x00;
    TEST_ASSERT_EQUAL_UINT32(0, app_image_length(rd, &img, 1 << 20));
    img = make_image({100}, true);
    TEST_ASSERT_EQUAL_UINT32(0, app_image_length(rd, &img, 50));          // slot too small
    img[24 + 4] = 0xFF; img[24 + 7] = 0x7F;                               // absurd segment length
    TEST_ASSERT_EQUAL_UINT32(0, app_image_length(rd, &img, 1 << 20));
}

void test_hash_matches_whole_buffer_digest() {
    auto img = make_image({3000, 4097}, true);
    uint8_t scratch[1000];
    char got[65], want[65];
    int paced = 0;
    static int* pc; pc = &paced;
    TEST_ASSERT_TRUE(hash_image(rd, &img, (uint32_t)img.size(), scratch, sizeof(scratch), [] { ++*pc; }, got));
    Sha256 s; s.update(img.data(), img.size()); s.final_hex(want);
    TEST_ASSERT_EQUAL_STRING(want, got);
    TEST_ASSERT_TRUE(paced > 1);
}

void test_hash_fails_on_read_error() {
    auto img = make_image({100}, true);
    uint8_t scratch[64];
    char out[65];
    TEST_ASSERT_FALSE(hash_image(rd, &img, (uint32_t)img.size() + 10, scratch, sizeof(scratch), nullptr, out));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_length_with_appended_digest);
    RUN_TEST(test_length_without_appended_digest);
    RUN_TEST(test_length_covers_every_alignment);
    RUN_TEST(test_rejects_bad_magic_and_overrun);
    RUN_TEST(test_hash_matches_whole_buffer_digest);
    RUN_TEST(test_hash_fails_on_read_error);
    return UNITY_END();
}
