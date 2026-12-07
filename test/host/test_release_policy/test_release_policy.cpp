/* Release version + update policy — host, no hardware. */
#include <unity.h>
#include <string.h>
#include "services/release/policy.h"
#include "services/release/version.h"

using namespace release;

void setUp() {}
void tearDown() {}

static Version V(const char* s) {
    Version v;
    TEST_ASSERT_TRUE_MESSAGE(parse_version(s, &v), s);
    return v;
}

// ── version parsing ────────────────────────────────────────────────────────

void test_parse_release_and_rc() {
    Version v = V("1.2.3");
    TEST_ASSERT_EQUAL_UINT32(1, v.major);
    TEST_ASSERT_EQUAL_UINT32(2, v.minor);
    TEST_ASSERT_EQUAL_UINT32(3, v.patch);
    TEST_ASSERT_EQUAL_INT32(-1, v.rc);
    v = V("v10.0.7-rc.4");
    TEST_ASSERT_EQUAL_UINT32(10, v.major);
    TEST_ASSERT_EQUAL_INT32(4, v.rc);
}

void test_parse_strips_only_one_v() {
    Version v;
    TEST_ASSERT_FALSE(parse_version("vv1.2.3", &v));
}

void test_parse_rejects_non_release_versions() {
    const char* bad[] = {
        "", "unknown", "5bafb48", "v1.2.3-5-g1a2b3c4", "1.2.3-dirty",
        "v1.2.3-5-g1a2b3c4-dirty", "1.2", "1.2.3.4", "1.2.3-rc", "1.2.3-rc.",
        "1.2.3-beta.1", "1.2.3-rc.1-dirty", "01.2.3", "1.02.3", "1.2.3 ",
        "1.2.-3", "a.b.c", "1.2.3-rc.01", "99999999999.0.0",
    };
    for (const char* s : bad) {
        Version v;
        TEST_ASSERT_FALSE_MESSAGE(parse_version(s, &v), s);
    }
    Version v;
    TEST_ASSERT_FALSE(parse_version(nullptr, &v));
}

void test_parse_accepts_rc_zero() {
    TEST_ASSERT_EQUAL_INT32(0, V("1.0.0-rc.0").rc);
}

// ── ordering ───────────────────────────────────────────────────────────────

void test_ordering_chain() {
    const char* ascending[] = {"0.9.9", "1.2.9", "1.3.0-rc.1", "1.3.0-rc.2",
                               "1.3.0-rc.10", "1.3.0", "1.3.1", "2.0.0-rc.1", "2.0.0"};
    const size_t n = sizeof(ascending) / sizeof(ascending[0]);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            int c = compare_versions(V(ascending[i]), V(ascending[j]));
            if (i < j) TEST_ASSERT_TRUE_MESSAGE(c < 0, ascending[i]);
            if (i > j) TEST_ASSERT_TRUE_MESSAGE(c > 0, ascending[i]);
            if (i == j) TEST_ASSERT_EQUAL_INT(0, c);
        }
    }
}

void test_v_prefix_is_ignored_in_comparison() {
    TEST_ASSERT_EQUAL_INT(0, compare_versions(V("v1.2.0"), V("1.2.0")));
}

// ── eligibility ────────────────────────────────────────────────────────────

static const char* kBoard = "crowpanel_21_round";

static Decision online(const char* running, Channel ch, const char* cand,
                       const char* board = nullptr, RollbackMemory rb = RollbackMemory()) {
    Candidate c{cand, board ? board : kBoard};
    return decide(Transport::kOnline, running, kBoard, ch, c, rb);
}
static Decision lan(const char* running, const char* cand, const char* board = nullptr) {
    Candidate c{cand, board ? board : kBoard};
    return decide(Transport::kLan, running, kBoard, Channel::kProduction, c, RollbackMemory());
}

void test_newer_is_accepted() {
    TEST_ASSERT_TRUE(online("v1.2.0", Channel::kProduction, "1.2.1") == Decision::kInstall);
}
void test_same_version_is_up_to_date() {
    TEST_ASSERT_TRUE(online("v1.2.0", Channel::kProduction, "1.2.0") == Decision::kUpToDate);
}
void test_lower_is_downgrade() {
    TEST_ASSERT_TRUE(online("1.3.0", Channel::kProduction, "1.2.9") == Decision::kDowngrade);
}
void test_rc_below_its_release_is_downgrade() {
    TEST_ASSERT_TRUE(online("1.3.0", Channel::kPrerelease, "1.3.0-rc.2") == Decision::kDowngrade);
}
void test_production_refuses_release_candidate() {
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "1.3.0-rc.1") == Decision::kChannelMismatch);
}
void test_prerelease_accepts_rc_and_release() {
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kPrerelease, "1.3.0-rc.1") == Decision::kInstall);
    TEST_ASSERT_TRUE(online("1.3.0-rc.1", Channel::kPrerelease, "1.3.0") == Decision::kInstall);
}
void test_switch_to_production_while_on_newer_rc_does_not_downgrade() {
    // On 1.3.0-rc.1, production still offers 1.2.0 → refused as a downgrade.
    TEST_ASSERT_TRUE(online("1.3.0-rc.1", Channel::kProduction, "1.2.0") == Decision::kDowngrade);
    TEST_ASSERT_TRUE(online("1.3.0-rc.1", Channel::kProduction, "1.3.0") == Decision::kInstall);
}
void test_board_mismatch() {
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "1.2.1", "ref_rect_stub") == Decision::kBoardMismatch);
}
void test_dev_builds_never_self_update_online() {
    const char* dev[] = {"v1.2.0-5-g1a2b3c4", "1.2.0-dirty", "5bafb48", "unknown", ""};
    for (const char* d : dev) {
        TEST_ASSERT_TRUE_MESSAGE(online(d, Channel::kProduction, "9.9.9") == Decision::kDevBuild, d);
    }
}
void test_garbage_manifest_version_is_invalid() {
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "latest") == Decision::kManifestInvalid);
    Candidate c{nullptr, kBoard};
    TEST_ASSERT_TRUE(decide(Transport::kOnline, "1.2.0", kBoard, Channel::kProduction, c,
                            RollbackMemory()) == Decision::kManifestInvalid);
}

// ── LAN transport differs only in the unattended-operation rules ───────────

void test_lan_replaces_a_dev_build() {
    TEST_ASSERT_TRUE(lan("v1.2.0-5-g1a2b3c4", "1.2.0") == Decision::kInstall);
    TEST_ASSERT_TRUE(lan("unknown", "0.0.1") == Decision::kInstall);
}
void test_lan_ignores_channel() {
    TEST_ASSERT_TRUE(lan("1.2.0", "1.3.0-rc.1") == Decision::kInstall);
}
void test_lan_still_refuses_downgrade_and_equal_and_wrong_board() {
    TEST_ASSERT_TRUE(lan("1.3.0", "1.2.0") == Decision::kDowngrade);
    TEST_ASSERT_TRUE(lan("1.3.0", "1.3.0") == Decision::kUpToDate);
    TEST_ASSERT_TRUE(lan("1.3.0", "1.3.1", "ref_rect_stub") == Decision::kBoardMismatch);
}

// ── rollback memory ────────────────────────────────────────────────────────

void test_rollback_one_retry_then_blocked() {
    RollbackMemory m;
    TEST_ASSERT_FALSE(rollback_blocked(m, "1.3.0"));
    rollback_record(&m, "v1.3.0");
    TEST_ASSERT_FALSE(rollback_blocked(m, "1.3.0"));             // one retry allowed
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "1.3.0", nullptr, m) == Decision::kInstall);
    rollback_record(&m, "1.3.0");
    TEST_ASSERT_TRUE(rollback_blocked(m, "v1.3.0"));
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "1.3.0", nullptr, m) == Decision::kRolledBackBlocked);
    TEST_ASSERT_TRUE(online("1.2.0", Channel::kProduction, "1.3.1", nullptr, m) == Decision::kInstall);
}
void test_rollback_other_version_restarts_count_and_clear_works() {
    RollbackMemory m;
    rollback_record(&m, "1.3.0");
    rollback_record(&m, "1.3.1");
    TEST_ASSERT_EQUAL_UINT8(1, m.count);
    rollback_record(&m, "1.3.1");
    TEST_ASSERT_TRUE(rollback_blocked(m, "1.3.1"));
    rollback_clear(&m);
    TEST_ASSERT_FALSE(rollback_blocked(m, "1.3.1"));
}
void test_lan_ignores_rollback_block() {
    RollbackMemory m;
    rollback_record(&m, "1.3.0");
    rollback_record(&m, "1.3.0");
    Candidate c{"1.3.0", kBoard};
    TEST_ASSERT_TRUE(decide(Transport::kLan, "1.2.0", kBoard, Channel::kProduction, c, m) == Decision::kInstall);
}

void test_decision_result_strings() {
    TEST_ASSERT_EQUAL_STRING("downgrade_refused", result_str(decision_result(Decision::kDowngrade)));
    TEST_ASSERT_EQUAL_STRING("channel_mismatch", result_str(decision_result(Decision::kChannelMismatch)));
    TEST_ASSERT_EQUAL_STRING("dev_build", result_str(decision_result(Decision::kDevBuild)));
    TEST_ASSERT_EQUAL_STRING("rolled_back", result_str(decision_result(Decision::kRolledBackBlocked)));
    TEST_ASSERT_EQUAL_STRING("none", result_str(Result::kNone));
}

// ── schedule ───────────────────────────────────────────────────────────────

void test_next_check_is_within_22_to_26_hours() {
    const uint32_t h = 3600u * 1000u;
    uint32_t lo = 0xFFFFFFFFu, hi = 0;
    for (uint32_t r = 0; r < 200000; r += 7) {
        uint32_t d = next_check_delay_ms(r * 2654435761u);
        if (d < lo) lo = d;
        if (d > hi) hi = d;
    }
    TEST_ASSERT_TRUE(lo >= 22 * h);
    TEST_ASSERT_TRUE(hi <= 26 * h);
    TEST_ASSERT_TRUE(hi - lo > 3 * h);  // actually jittered, not constant
}
void test_next_check_differs_between_devices() {
    TEST_ASSERT_TRUE(next_check_delay_ms(1) != next_check_delay_ms(1234567));
}
void test_backoff_doubles_and_caps() {
    const uint32_t m = 60u * 1000u;
    TEST_ASSERT_EQUAL_UINT32(0, backoff_delay_ms(0));
    TEST_ASSERT_EQUAL_UINT32(15 * m, backoff_delay_ms(1));
    TEST_ASSERT_EQUAL_UINT32(30 * m, backoff_delay_ms(2));
    TEST_ASSERT_EQUAL_UINT32(60 * m, backoff_delay_ms(3));
    TEST_ASSERT_EQUAL_UINT32(120 * m, backoff_delay_ms(4));
    TEST_ASSERT_EQUAL_UINT32(240 * m, backoff_delay_ms(5));
    TEST_ASSERT_EQUAL_UINT32(360 * m, backoff_delay_ms(6));
    TEST_ASSERT_EQUAL_UINT32(360 * m, backoff_delay_ms(7));
    TEST_ASSERT_EQUAL_UINT32(360 * m, backoff_delay_ms(1000000));
}
void test_first_check_is_ten_minutes() {
    TEST_ASSERT_EQUAL_UINT32(600000u, kFirstCheckDelayMs);
}

// ── redirect hosts ─────────────────────────────────────────────────────────

void test_redirect_allows_github_hosts() {
    TEST_ASSERT_TRUE(redirect_target_allowed("https://github.com/o/r/releases/download/x/y"));
    TEST_ASSERT_TRUE(redirect_target_allowed("https://objects.githubusercontent.com/abc?x=1"));
    TEST_ASSERT_TRUE(redirect_target_allowed("https://release-assets.githubusercontent.com/a"));
    TEST_ASSERT_TRUE(redirect_target_allowed("HTTPS://GitHub.COM/x"));
    TEST_ASSERT_TRUE(redirect_target_allowed("https://github.com:443/x"));
    TEST_ASSERT_TRUE(redirect_target_allowed("https://github.com"));
}
void test_redirect_refuses_lookalikes_and_other_schemes() {
    const char* bad[] = {
        "https://evilgithub.com/x", "https://github.com.evil.com/x",
        "https://notgithubusercontent.com/x", "https://githubusercontent.com.evil/x",
        "http://github.com/x", "ftp://github.com/x", "//github.com/x", "github.com/x",
        "https://evil.com/github.com", "https://evil.com?github.com", "https://",
        "https://user@github.com/x", "https://github.com@evil.com/x",
        "https://.github.com/x", "", "https://-github.com/x",
    };
    for (const char* u : bad) {
        TEST_ASSERT_FALSE_MESSAGE(redirect_target_allowed(u), u);
    }
    TEST_ASSERT_FALSE(redirect_target_allowed(nullptr));
}
void test_max_redirects_is_three() {
    TEST_ASSERT_EQUAL_INT(3, kMaxRedirects);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parse_release_and_rc);
    RUN_TEST(test_parse_strips_only_one_v);
    RUN_TEST(test_parse_rejects_non_release_versions);
    RUN_TEST(test_parse_accepts_rc_zero);
    RUN_TEST(test_ordering_chain);
    RUN_TEST(test_v_prefix_is_ignored_in_comparison);
    RUN_TEST(test_newer_is_accepted);
    RUN_TEST(test_same_version_is_up_to_date);
    RUN_TEST(test_lower_is_downgrade);
    RUN_TEST(test_rc_below_its_release_is_downgrade);
    RUN_TEST(test_production_refuses_release_candidate);
    RUN_TEST(test_prerelease_accepts_rc_and_release);
    RUN_TEST(test_switch_to_production_while_on_newer_rc_does_not_downgrade);
    RUN_TEST(test_board_mismatch);
    RUN_TEST(test_dev_builds_never_self_update_online);
    RUN_TEST(test_garbage_manifest_version_is_invalid);
    RUN_TEST(test_lan_replaces_a_dev_build);
    RUN_TEST(test_lan_ignores_channel);
    RUN_TEST(test_lan_still_refuses_downgrade_and_equal_and_wrong_board);
    RUN_TEST(test_rollback_one_retry_then_blocked);
    RUN_TEST(test_rollback_other_version_restarts_count_and_clear_works);
    RUN_TEST(test_lan_ignores_rollback_block);
    RUN_TEST(test_decision_result_strings);
    RUN_TEST(test_next_check_is_within_22_to_26_hours);
    RUN_TEST(test_next_check_differs_between_devices);
    RUN_TEST(test_backoff_doubles_and_caps);
    RUN_TEST(test_first_check_is_ten_minutes);
    RUN_TEST(test_redirect_allows_github_hosts);
    RUN_TEST(test_redirect_refuses_lookalikes_and_other_schemes);
    RUN_TEST(test_max_redirects_is_three);
    return UNITY_END();
}
