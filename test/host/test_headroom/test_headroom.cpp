/* Headroom wait decision — host, no hardware. */
#include <unity.h>
#include "services/headroom.h"

void setUp() {}
void tearDown() {}

void test_immediate_when_plenty() {
    uint32_t slept = 0;
    auto r = headroom::wait([] { return 60000u; }, [&](uint32_t ms) { slept += ms; }, 40960, 250, 6000);
    TEST_ASSERT_TRUE(r == headroom::Result::kImmediate);
    TEST_ASSERT_EQUAL_UINT32(0, slept);
}

void test_waits_then_starts() {
    uint32_t slept = 0;
    auto r = headroom::wait([&] { return slept >= 1000 ? 50000u : 10000u; },
                            [&](uint32_t ms) { slept += ms; }, 40960, 250, 6000);
    TEST_ASSERT_TRUE(r == headroom::Result::kWaited);
    TEST_ASSERT_EQUAL_UINT32(1000, slept);
}

void test_gives_up_when_low() {
    uint32_t slept = 0;
    auto r = headroom::wait([] { return 1000u; }, [&](uint32_t ms) { slept += ms; }, 40960, 250, 6000);
    TEST_ASSERT_TRUE(r == headroom::Result::kGaveUp);
    TEST_ASSERT_EQUAL_UINT32(6000, slept);
}

void test_boundary_exactly_at_threshold() {
    auto r = headroom::wait([] { return 40960u; }, [](uint32_t) {}, 40960, 250, 6000);
    TEST_ASSERT_TRUE(r == headroom::Result::kImmediate);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_immediate_when_plenty);
    RUN_TEST(test_waits_then_starts);
    RUN_TEST(test_gives_up_when_low);
    RUN_TEST(test_boundary_exactly_at_threshold);
    return UNITY_END();
}
