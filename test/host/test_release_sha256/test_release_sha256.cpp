/* SHA-256 — host, no hardware. Known-answer vectors from FIPS 180-4 / NIST. */
#include <unity.h>
#include <string.h>
#include <string>
#include "services/release/sha256.h"

using release::Sha256;

void setUp() {}
void tearDown() {}

static std::string hash(const std::string& s) {
    Sha256 h;
    h.update(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    char out[65];
    h.final_hex(out);
    return out;
}

void test_empty() {
    TEST_ASSERT_EQUAL_STRING("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", hash("").c_str());
}
void test_abc() {
    TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", hash("abc").c_str());
}
void test_two_block_message() {
    TEST_ASSERT_EQUAL_STRING("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
                             hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq").c_str());
}
void test_million_a() {
    Sha256 h;
    std::string chunk(1000, 'a');
    for (int i = 0; i < 1000; ++i) h.update(reinterpret_cast<const uint8_t*>(chunk.data()), chunk.size());
    char out[65];
    h.final_hex(out);
    TEST_ASSERT_EQUAL_STRING("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", out);
}
void test_padding_boundaries() {
    // Lengths around the 55/56/63/64 byte padding edges, compared against a
    // single-shot hash of the same data fed in odd-sized pieces.
    for (size_t n : {54u, 55u, 56u, 57u, 63u, 64u, 65u, 119u, 120u, 127u, 128u, 129u}) {
        std::string data(n, 'x');
        for (size_t i = 0; i < n; ++i) data[i] = static_cast<char>(i * 7 + n);
        Sha256 pieces;
        size_t off = 0, step = 1;
        while (off < n) {
            size_t take = step < n - off ? step : n - off;
            pieces.update(reinterpret_cast<const uint8_t*>(data.data()) + off, take);
            off += take;
            step = step * 2 + 1;
        }
        char a[65];
        pieces.final_hex(a);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(hash(data).c_str(), a, "split feed must equal one-shot");
    }
}
void test_reset_allows_reuse() {
    Sha256 h;
    h.update(reinterpret_cast<const uint8_t*>("garbage"), 7);
    h.reset();
    h.update(reinterpret_cast<const uint8_t*>("abc"), 3);
    char out[65];
    h.final_hex(out);
    TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", out);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_empty);
    RUN_TEST(test_abc);
    RUN_TEST(test_two_block_message);
    RUN_TEST(test_million_a);
    RUN_TEST(test_padding_boundaries);
    RUN_TEST(test_reset_allows_reuse);
    return UNITY_END();
}
