/* Rollback and image-health decisions — host, no hardware. */
#include <unity.h>
#include <string.h>
#include <initializer_list>
#include "services/release/boot_health.h"
#include "services/release/policy.h"

using namespace release;

void setUp() {}
void tearDown() {}

static BootInputs in(bool pending, bool invalid, uint8_t src, const char* stored, const char* running) {
    return BootInputs{pending, invalid, src, stored, running};
}

// ── boot assessment ────────────────────────────────────────────────────────

void test_first_boot_of_a_new_image_is_pending_not_rolled_back() {
    BootAssessment a = assess_boot(in(true, false, 1, "1.3.0", "v1.3.0"));
    TEST_ASSERT_TRUE(a.pending_verify);
    TEST_ASSERT_FALSE(a.rolled_back);
    TEST_ASSERT_FALSE(a.clear_install_record);
}
void test_unsigned_lan_first_boot_is_pending_not_rolled_back() {
    BootAssessment a = assess_boot(in(true, false, 3, "?", "1.3.0"));
    TEST_ASSERT_TRUE(a.pending_verify);
    TEST_ASSERT_FALSE(a.rolled_back);
}
void test_online_install_rolled_back_is_remembered() {
    BootAssessment a = assess_boot(in(false, true, 1, "1.3.0", "1.2.0"));
    TEST_ASSERT_FALSE(a.pending_verify);
    TEST_ASSERT_TRUE(a.rolled_back);
    TEST_ASSERT_TRUE(a.record_in_memory);
    TEST_ASSERT_TRUE(a.clear_install_record);
}
void test_lan_install_rolled_back_is_not_held_against_the_version() {
    for (uint8_t src : {2, 3}) {
        BootAssessment a = assess_boot(in(false, true, src, "1.3.0", "1.2.0"));
        TEST_ASSERT_TRUE(a.rolled_back);
        TEST_ASSERT_FALSE(a.record_in_memory);
        TEST_ASSERT_TRUE(a.clear_install_record);
    }
}
void test_unsigned_lan_install_rolled_back() {
    BootAssessment a = assess_boot(in(false, true, 3, "?", "1.2.0"));
    TEST_ASSERT_TRUE(a.rolled_back);
    TEST_ASSERT_FALSE(a.record_in_memory);
}
void test_confirmed_install_later_is_not_a_rollback() {
    // The bootloader still remembers an old invalid slot, but the record matches
    // what is running: nothing to report.
    BootAssessment a = assess_boot(in(false, true, 1, "1.3.0", "v1.3.0"));
    TEST_ASSERT_FALSE(a.rolled_back);
    TEST_ASSERT_FALSE(a.clear_install_record);
}
void test_no_record_means_nothing_to_report() {
    TEST_ASSERT_FALSE(assess_boot(in(false, true, 0, "", "1.2.0")).rolled_back);
    TEST_ASSERT_FALSE(assess_boot(in(false, true, 0, nullptr, "1.2.0")).rolled_back);
}
void test_no_invalid_slot_means_no_rollback_even_if_versions_differ() {
    // e.g. the device was reflashed over USB after the install.
    TEST_ASSERT_FALSE(assess_boot(in(false, false, 1, "1.3.0", "1.2.0-dirty")).rolled_back);
}
void test_the_rollback_is_reported_only_once() {
    // After handling, the caller clears the record; the next boot sees none.
    BootAssessment first = assess_boot(in(false, true, 1, "1.3.0", "1.2.0"));
    TEST_ASSERT_TRUE(first.rolled_back);
    TEST_ASSERT_FALSE(assess_boot(in(false, true, 0, "", "1.2.0")).rolled_back);
}

// ── confirming health ──────────────────────────────────────────────────────

void test_confirms_only_when_everything_is_healthy() {
    TEST_ASSERT_TRUE(ready_to_confirm(true, true, 60000, 100));
    TEST_ASSERT_FALSE(ready_to_confirm(true, true, 59999, 100));     // not long enough
    TEST_ASSERT_FALSE(ready_to_confirm(true, false, 90000, 100));    // WiFi down: stays pending
    TEST_ASSERT_FALSE(ready_to_confirm(true, true, 90000, 5000));    // interface task stalled
    TEST_ASSERT_FALSE(ready_to_confirm(false, true, 90000, 100));    // nothing pending
}
void test_wifi_down_for_a_long_time_never_confirms_or_rolls_back_by_itself() {
    // The decision is purely "not ready"; nothing in this logic reboots the device.
    for (uint32_t t = 60000; t < 100000000u; t += 7919000u) {
        TEST_ASSERT_FALSE(ready_to_confirm(true, false, t, 10));
    }
}

// ── rollback memory persisted across a rollback ────────────────────────────

void test_one_retry_then_blocked_via_the_recorded_memory() {
    RollbackMemory m;
    rollback_clear(&m);
    BootAssessment a = assess_boot(in(false, true, 1, "1.3.0", "1.2.0"));
    TEST_ASSERT_TRUE(a.record_in_memory);
    rollback_record(&m, "1.3.0");
    Candidate c{"1.3.0", "b"};
    TEST_ASSERT_TRUE(decide(Transport::kOnline, "1.2.0", "b", Channel::kProduction, c, m) == Decision::kInstall);
    a = assess_boot(in(false, true, 1, "1.3.0", "1.2.0"));          // rolled back again
    rollback_record(&m, "1.3.0");
    TEST_ASSERT_TRUE(decide(Transport::kOnline, "1.2.0", "b", Channel::kProduction, c, m) == Decision::kRolledBackBlocked);
    Candidate newer{"1.3.1", "b"};
    TEST_ASSERT_TRUE(decide(Transport::kOnline, "1.2.0", "b", Channel::kProduction, newer, m) == Decision::kInstall);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_boot_of_a_new_image_is_pending_not_rolled_back);
    RUN_TEST(test_unsigned_lan_first_boot_is_pending_not_rolled_back);
    RUN_TEST(test_online_install_rolled_back_is_remembered);
    RUN_TEST(test_lan_install_rolled_back_is_not_held_against_the_version);
    RUN_TEST(test_unsigned_lan_install_rolled_back);
    RUN_TEST(test_confirmed_install_later_is_not_a_rollback);
    RUN_TEST(test_no_record_means_nothing_to_report);
    RUN_TEST(test_no_invalid_slot_means_no_rollback_even_if_versions_differ);
    RUN_TEST(test_the_rollback_is_reported_only_once);
    RUN_TEST(test_confirms_only_when_everything_is_healthy);
    RUN_TEST(test_wifi_down_for_a_long_time_never_confirms_or_rolls_back_by_itself);
    RUN_TEST(test_one_retry_then_blocked_via_the_recorded_memory);
    return UNITY_END();
}
