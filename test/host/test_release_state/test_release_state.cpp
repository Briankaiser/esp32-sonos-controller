/* Online-update state and its /status rendering — host, no hardware. */
#include <unity.h>
#include <string.h>
#include <string>
#include "services/release/state.h"

using namespace release;

void setUp() {}
void tearDown() {}

static std::string render(const Snapshot& s, uint32_t now = 0) {
    char buf[1024];
    size_t n = write_status_json(s, now, buf, sizeof(buf));
    TEST_ASSERT_TRUE(n < sizeof(buf));
    return std::string(buf);
}

void test_default_device_status() {
    state::init(false, Channel::kProduction, InstallSource::kUnknown, "", "1.0.0");
    std::string j = render(state::snapshot());
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"online_update\": {"));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"enabled\": false"));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"channel\": \"production\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"last_result\": \"none\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"last_check_age_s\": null"));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"latest_version\": \"\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"pending_verify\": false"));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"install_source\": \"unknown\""));
}

void test_fragment_ends_with_a_comma_for_splicing() {
    std::string j = render(Snapshot());
    TEST_ASSERT_EQUAL_CHAR('\n', j[j.size() - 1]);
    TEST_ASSERT_EQUAL_CHAR(',', j[j.size() - 2]);
    TEST_ASSERT_EQUAL_CHAR('}', j[j.size() - 3]);
}

void test_check_age_counts_seconds_since_the_check() {
    state::init(true, Channel::kPrerelease, InstallSource::kUnknown, "", "1.0.0");
    state::record_check(Result::kUpToDate, 10000);
    std::string j = render(state::snapshot(), 75500);
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"last_check_age_s\": 65"));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"last_result\": \"up_to_date\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"channel\": \"prerelease\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"enabled\": true"));
}

void test_check_age_survives_uptime_wraparound() {
    Snapshot s;
    s.checked = true;
    s.last_check_ms = 0xFFFFFF00u;
    std::string j = render(s, 0x00000100u);   // 0x200 ms later across the wrap
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"last_check_age_s\": 0"));
}

void test_latest_version_and_pending_verify_are_reported() {
    state::init(true, Channel::kProduction, InstallSource::kUnknown, "", "1.0.0");
    state::set_latest_version("1.3.0");
    state::set_pending_verify(true);
    std::string j = render(state::snapshot());
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"latest_version\": \"1.3.0\""));
    TEST_ASSERT_NOT_NULL(strstr(j.c_str(), "\"pending_verify\": true"));
}

void test_set_result_does_not_count_as_a_check() {
    state::init(true, Channel::kProduction, InstallSource::kUnknown, "", "1.0.0");
    state::set_result(Result::kRolledBack);
    Snapshot s = state::snapshot();
    TEST_ASSERT_FALSE(s.checked);
    TEST_ASSERT_TRUE(s.last_result == Result::kRolledBack);
}

void test_install_source_trusted_only_for_the_image_that_recorded_it() {
    state::init(false, Channel::kProduction, InstallSource::kLan, "1.2.0", "1.2.0");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kLan);
    // Reflashed over USB since: the recorded version no longer matches.
    state::init(false, Channel::kProduction, InstallSource::kLan, "1.2.0", "1.2.0-dirty");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kUnknown);
    state::init(false, Channel::kProduction, InstallSource::kOnline, nullptr, "1.2.0");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kUnknown);
}

void test_install_source_version_ignores_a_leading_v() {
    state::init(false, Channel::kProduction, InstallSource::kLan, "1.3.0", "v1.3.0");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kLan);
    state::init(false, Channel::kProduction, InstallSource::kLan, "v1.3.0", "1.3.0");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kLan);
    state::init(false, Channel::kProduction, InstallSource::kLan, "1.3.0", "v1.3.1");
    TEST_ASSERT_TRUE(state::snapshot().install_source == InstallSource::kUnknown);
}

void test_install_source_strings() {
    TEST_ASSERT_EQUAL_STRING("online", install_source_str(InstallSource::kOnline));
    TEST_ASSERT_EQUAL_STRING("lan", install_source_str(InstallSource::kLan));
    TEST_ASSERT_EQUAL_STRING("lan_unsigned", install_source_str(InstallSource::kLanUnsigned));
    TEST_ASSERT_EQUAL_STRING("unknown", install_source_str(InstallSource::kUnknown));
}

void test_long_version_is_truncated_not_overflowed() {
    state::init(false, Channel::kProduction, InstallSource::kUnknown, "", "1.0.0");
    state::set_latest_version("1.2.3-rc.99999999999999999999999999999999999");
    Snapshot s = state::snapshot();
    TEST_ASSERT_EQUAL_UINT32(sizeof(s.latest_version) - 1, strlen(s.latest_version));
}

void test_small_buffer_is_truncated_safely() {
    char buf[16];
    size_t need = write_status_json(Snapshot(), 0, buf, sizeof(buf));
    TEST_ASSERT_TRUE(need > sizeof(buf));
    TEST_ASSERT_EQUAL_UINT32(sizeof(buf) - 1, strlen(buf));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_default_device_status);
    RUN_TEST(test_fragment_ends_with_a_comma_for_splicing);
    RUN_TEST(test_check_age_counts_seconds_since_the_check);
    RUN_TEST(test_check_age_survives_uptime_wraparound);
    RUN_TEST(test_latest_version_and_pending_verify_are_reported);
    RUN_TEST(test_set_result_does_not_count_as_a_check);
    RUN_TEST(test_install_source_trusted_only_for_the_image_that_recorded_it);
    RUN_TEST(test_install_source_version_ignores_a_leading_v);
    RUN_TEST(test_install_source_strings);
    RUN_TEST(test_long_version_is_truncated_not_overflowed);
    RUN_TEST(test_small_buffer_is_truncated_safely);
    return UNITY_END();
}
