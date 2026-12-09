/* Hex formatting of the image digest — host, no hardware. */
#include <unity.h>
#include <string.h>
#include "services/image_digest_hex.h"

void setUp() {}
void tearDown() {}

void test_all_zero_digest() {
    uint8_t d[32] = {0};
    char out[65];
    digest_to_hex(d, out);
    TEST_ASSERT_EQUAL_STRING("0000000000000000000000000000000000000000000000000000000000000000", out);
}

void test_known_sha256_of_abc() {
    // SHA-256("abc")
    const uint8_t d[32] = {0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
                           0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    char out[65];
    digest_to_hex(d, out);
    TEST_ASSERT_EQUAL_STRING("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", out);
}

void test_output_is_lowercase_and_terminated() {
    uint8_t d[32];
    memset(d, 0xAB, sizeof(d));
    char out[65];
    memset(out, 'x', sizeof(out));
    digest_to_hex(d, out);
    TEST_ASSERT_EQUAL(64, (int)strlen(out));
    TEST_ASSERT_EQUAL_CHAR('a', out[0]);
    TEST_ASSERT_EQUAL_CHAR('b', out[1]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_all_zero_digest);
    RUN_TEST(test_known_sha256_of_abc);
    RUN_TEST(test_output_is_lowercase_and_terminated);
    return UNITY_END();
}
