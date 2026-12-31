/* Rebuild-request coalescing — host, no hardware. */
#include <unity.h>
#include <string.h>
#include "services/display_recovery.h"

using display_recovery::Reason;

void setUp() { display_recovery::take(); }
void tearDown() {}

void test_no_request_takes_none() {
    TEST_ASSERT_EQUAL(Reason::kNone, display_recovery::take());
}
void test_single_request_is_taken_once() {
    display_recovery::request(Reason::kSettings);
    TEST_ASSERT_EQUAL(Reason::kSettings, display_recovery::take());
    TEST_ASSERT_EQUAL(Reason::kNone, display_recovery::take());
}
void test_burst_coalesces_to_one_take_with_latest_reason() {
    display_recovery::request(Reason::kConfirm);
    display_recovery::request(Reason::kSettings);
    display_recovery::request(Reason::kFirmwareWrite);
    TEST_ASSERT_EQUAL(Reason::kFirmwareWrite, display_recovery::take());
    TEST_ASSERT_EQUAL(Reason::kNone, display_recovery::take());
}
void test_request_after_take_is_seen_again() {
    display_recovery::request(Reason::kConfirm);
    display_recovery::take();
    display_recovery::request(Reason::kWake);
    TEST_ASSERT_EQUAL(Reason::kWake, display_recovery::take());
}
void test_peek_reads_without_clearing() {
    TEST_ASSERT_EQUAL(Reason::kNone, display_recovery::peek());
    display_recovery::request(Reason::kSettings);
    TEST_ASSERT_EQUAL(Reason::kSettings, display_recovery::peek());
    TEST_ASSERT_EQUAL(Reason::kSettings, display_recovery::peek());
    TEST_ASSERT_EQUAL(Reason::kSettings, display_recovery::take());
    TEST_ASSERT_EQUAL(Reason::kNone, display_recovery::peek());
}
void test_reason_names_match_the_logged_triggers() {
    TEST_ASSERT_EQUAL_STRING("confirm",        display_recovery::name(Reason::kConfirm));
    TEST_ASSERT_EQUAL_STRING("settings",       display_recovery::name(Reason::kSettings));
    TEST_ASSERT_EQUAL_STRING("firmware-write", display_recovery::name(Reason::kFirmwareWrite));
    TEST_ASSERT_EQUAL_STRING("wake",           display_recovery::name(Reason::kWake));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_no_request_takes_none);
    RUN_TEST(test_single_request_is_taken_once);
    RUN_TEST(test_burst_coalesces_to_one_take_with_latest_reason);
    RUN_TEST(test_request_after_take_is_seen_again);
    RUN_TEST(test_peek_reads_without_clearing);
    RUN_TEST(test_reason_names_match_the_logged_triggers);
    return UNITY_END();
}
