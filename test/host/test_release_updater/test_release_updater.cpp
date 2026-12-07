/* Online update check, install sequencing and schedule — host, no hardware.
 *
 * The network, flash, clock and idle gate are scripted fakes; the verification
 * step is the injected stand-in described in release_test_util.h. */
#include <unity.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>
#include "services/release/schedule.h"
#include "services/release/updater.h"
#include "release_test_util.h"

using namespace release;

void setUp() {}
void tearDown() {}

// ── fakes ──────────────────────────────────────────────────────────────────

struct MemSink : FlashSink {
    size_t slot = 4 * 1024 * 1024;
    bool begun = false, ended = false, aborted = false, fail_begin = false;
    std::string data;
    size_t slot_size() override { return slot; }
    bool begin(size_t) override { if (fail_begin) return false; begun = true; return true; }
    bool write(const uint8_t* p, size_t n) override { data.append(reinterpret_cast<const char*>(p), n); return true; }
    bool end() override { ended = true; return true; }
    void abort() override { aborted = true; }
};

struct FakeNet : Net {
    struct Reply { Status status = Status::kOk; std::string body; };
    std::map<std::string, Reply> replies;
    std::vector<std::string> requested;
    size_t chunk = 900;
    int disable_after_chunks = -1;          // flips the enabled flag mid-download
    int* chunks_seen = nullptr;
    bool* enabled_flag = nullptr;

    Status get(const char* url, size_t max_bytes, BodySink sink, void* ctx) override {
        requested.push_back(url);
        auto it = replies.find(url);
        if (it == replies.end()) return Status::kNotFound;
        const Reply& r = it->second;
        if (r.status != Status::kOk && r.body.empty()) return r.status;
        if (r.body.size() > max_bytes) return Status::kTooLarge;
        int n = 0;
        for (size_t i = 0; i < r.body.size(); i += chunk) {
            if (disable_after_chunks >= 0 && n == disable_after_chunks && enabled_flag) *enabled_flag = false;
            size_t take = r.body.size() - i < chunk ? r.body.size() - i : chunk;
            if (!sink(ctx, reinterpret_cast<const uint8_t*>(r.body.data()) + i, take)) return Status::kAborted;
            ++n;
        }
        return r.status;
    }
};

static bool g_clock = true, g_idle = true, g_enabled = true, g_pending = false;
static bool clock_set() { return g_clock; }
static bool idle() { return g_idle; }
static bool enabled() { return g_enabled; }
static bool pending() { return g_pending; }
static bool url_ok(const char* u) { return redirect_target_allowed(u); }

static const std::string kImage = std::string("\xE9", 1) + std::string(6000, 'Z') + "app";
static const char* kManifestUrl =
    "https://github.com/Briankaiser/esp32-sonos-controller/releases/download/channel-production/manifest-crowpanel_21_round.signed";
static const char* kPreManifestUrl =
    "https://github.com/Briankaiser/esp32-sonos-controller/releases/download/channel-prerelease/manifest-crowpanel_21_round.signed";
static const char* kImageUrl = "https://github.com/x/y.bin";   // what make_doc() puts in the manifest

struct Rig {
    FakeNet net;
    MemSink sink;
    UpdaterEnv env;
    Rig(const char* running = "1.2.0", Channel ch = Channel::kProduction) {
        g_clock = g_idle = g_enabled = true;
        g_pending = false;
        env = UpdaterEnv{&net, &sink, rtest::fake_verify, nullptr, running, "crowpanel_21_round", ch,
                         RollbackMemory(), clock_set, idle, enabled, default_manifest_url, url_ok, pending};
        net.enabled_flag = &g_enabled;
    }
    void offer(const std::string& doc, const char* url = nullptr) {
        net.replies[url ? url : (env.channel == Channel::kPrerelease ? kPreManifestUrl : kManifestUrl)].body = doc;
    }
    void host_image(const std::string& image) { net.replies[kImageUrl].body = image; }
};

// ── manifest URL ───────────────────────────────────────────────────────────

void test_manifest_url_is_per_channel_and_board() {
    char url[200];
    TEST_ASSERT_TRUE(default_manifest_url(url, sizeof(url), Channel::kProduction, "crowpanel_21_round"));
    TEST_ASSERT_EQUAL_STRING(kManifestUrl, url);
    TEST_ASSERT_TRUE(default_manifest_url(url, sizeof(url), Channel::kPrerelease, "ref_rect_stub"));
    TEST_ASSERT_NOT_NULL(strstr(url, "channel-prerelease/manifest-ref_rect_stub.signed"));
    TEST_ASSERT_FALSE(default_manifest_url(url, 20, Channel::kProduction, "crowpanel_21_round"));  // too small
    TEST_ASSERT_FALSE(default_manifest_url(url, sizeof(url), Channel::kProduction, ""));
}

// ── happy path ─────────────────────────────────────────────────────────────

void test_installs_a_newer_release() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("installed", result_str(o.result));
    TEST_ASSERT_TRUE(o.reboot);
    TEST_ASSERT_TRUE(r.sink.ended);
    TEST_ASSERT_TRUE(r.sink.data == kImage);
    TEST_ASSERT_EQUAL_STRING("1.3.0", o.latest_version);
    TEST_ASSERT_EQUAL_UINT32(2, r.net.requested.size());
    TEST_ASSERT_EQUAL_STRING(kManifestUrl, r.net.requested[0].c_str());
    TEST_ASSERT_EQUAL_STRING(kImageUrl, r.net.requested[1].c_str());
}

void test_up_to_date_downloads_nothing() {
    Rig r("v1.3.0");
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("up_to_date", result_str(o.result));
    TEST_ASSERT_FALSE(o.reboot);
    TEST_ASSERT_TRUE(o.manifest_ok);
    TEST_ASSERT_EQUAL_STRING("1.3.0", o.latest_version);
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
    TEST_ASSERT_FALSE(r.sink.begun);
}

void test_prerelease_channel_fetches_its_own_manifest() {
    Rig r("1.2.0", Channel::kPrerelease);
    r.offer(rtest::make_doc(kImage, "1.3.0-rc.1"));
    r.host_image(kImage);
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("installed", result_str(o.result));
    TEST_ASSERT_EQUAL_STRING(kPreManifestUrl, r.net.requested[0].c_str());
}

// ── policy refusals never download ─────────────────────────────────────────

static void expect_no_download(Rig& r, const char* want) {
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING(want, result_str(o.result));
    TEST_ASSERT_FALSE(o.reboot);
    TEST_ASSERT_FALSE(r.sink.begun);
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
}

void test_downgrade_is_refused() {
    Rig r("1.3.0");
    r.offer(rtest::make_doc(kImage, "1.2.0"));
    expect_no_download(r, "downgrade_refused");
}
void test_release_candidate_on_production_is_refused() {
    Rig r("1.2.0");
    r.offer(rtest::make_doc(kImage, "1.3.0-rc.1"));
    expect_no_download(r, "channel_mismatch");
}
void test_wrong_board_is_refused() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0", "ref_rect_stub"));
    expect_no_download(r, "board_mismatch");
}
void test_dev_build_never_updates() {
    Rig r("v1.2.0-3-gabc1234");
    r.offer(rtest::make_doc(kImage, "9.9.9"));
    expect_no_download(r, "dev_build");
}
void test_rolled_back_twice_is_not_retried() {
    Rig r;
    rollback_record(&r.env.rollbacks, "1.3.0");
    rollback_record(&r.env.rollbacks, "1.3.0");
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    expect_no_download(r, "rolled_back");
}
void test_rolled_back_once_is_retried() {
    Rig r;
    rollback_record(&r.env.rollbacks, "1.3.0");
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    TEST_ASSERT_EQUAL_STRING("installed", result_str(run_update_check(r.env).result));
}

// ── gates ──────────────────────────────────────────────────────────────────

void test_clock_unset_makes_no_connection() {
    Rig r;
    g_clock = false;
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("clock_unset", result_str(o.result));
    TEST_ASSERT_EQUAL_UINT32(0, r.net.requested.size());
}
void test_busy_defers_the_install_but_still_reports_the_version() {
    Rig r;
    g_idle = false;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("deferred_busy", result_str(o.result));
    TEST_ASSERT_TRUE(o.manifest_ok);
    TEST_ASSERT_EQUAL_STRING("1.3.0", o.latest_version);
    TEST_ASSERT_FALSE(r.sink.begun);
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
}

void test_unconfirmed_running_image_defers_the_install() {
    // The running image is the only rollback target until confirmed; never overwrite it.
    Rig r;
    g_pending = true;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("deferred_busy", result_str(o.result));
    TEST_ASSERT_TRUE(o.manifest_ok);
    TEST_ASSERT_FALSE(r.sink.begun);
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());      // manifest only, no image download
}
void test_install_goes_ahead_once_the_image_is_confirmed() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    g_pending = true;
    TEST_ASSERT_EQUAL_STRING("deferred_busy", result_str(run_update_check(r.env).result));
    g_pending = false;
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("installed", result_str(o.result));
    TEST_ASSERT_TRUE(o.reboot);
}
void test_a_second_install_is_not_started_while_one_holds_the_lock() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    r.sink.fail_begin = true;                                  // what a held install lock looks like
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("write_failed", result_str(o.result));
    TEST_ASSERT_FALSE(o.reboot);
}

// ── manifest problems ──────────────────────────────────────────────────────

void test_manifest_404() {
    Rig r;
    UpdateOutcome o = run_update_check(r.env);        // nothing offered
    TEST_ASSERT_EQUAL_STRING("not_found", result_str(o.result));
    TEST_ASSERT_FALSE(o.manifest_ok);
}
void test_transport_failures_map_to_results() {
    struct { Net::Status s; const char* want; } cases[] = {
        {Net::Status::kUnreachable, "unreachable"}, {Net::Status::kTlsFailed, "tls_failed"},
        {Net::Status::kRedirectRefused, "redirect_refused"}, {Net::Status::kMemoryWaitGaveUp, "memory_wait_gave_up"},
    };
    for (auto& c : cases) {
        Rig r;
        r.net.replies[kManifestUrl].status = c.s;
        TEST_ASSERT_EQUAL_STRING(c.want, result_str(run_update_check(r.env).result));
    }
}
void test_oversize_manifest_is_invalid() {
    Rig r;
    r.offer(std::string(kMaxManifestBytes + 1, 'a'));
    TEST_ASSERT_EQUAL_STRING("manifest_invalid", result_str(run_update_check(r.env).result));
}
void test_bad_signature_never_downloads() {
    Rig r;
    std::string doc = rtest::make_doc(kImage, "1.3.0");
    doc[doc.size() - 4] ^= 1;
    r.offer(doc);
    r.host_image(kImage);
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("signature_invalid", result_str(o.result));
    TEST_ASSERT_FALSE(o.manifest_ok);
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
}
void test_manifest_naming_a_foreign_host_is_refused_before_downloading() {
    Rig r;
    std::string payload = "{\"schema\":1,\"version\":\"1.3.0\",\"board\":\"crowpanel_21_round\","
                          "\"url\":\"https://evilgithub.com/a.bin\",\"size\":" + std::to_string(kImage.size()) +
                          ",\"sha256\":\"" + rtest::sha256_hex(kImage) + "\"}";
    r.offer("opensonos-manifest 1 primary " + rtest::b64(rtest::fake_sig(payload)) + "\n" + payload);
    r.net.replies["https://evilgithub.com/a.bin"].body = kImage;
    TEST_ASSERT_EQUAL_STRING("redirect_refused", result_str(run_update_check(r.env).result));
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
    TEST_ASSERT_FALSE(r.sink.begun);
}

// ── image problems ─────────────────────────────────────────────────────────

void test_tampered_image_is_discarded() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    std::string bad = kImage;
    bad[50] ^= 1;
    r.host_image(bad);
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("digest_mismatch", result_str(o.result));
    TEST_ASSERT_FALSE(o.reboot);
    TEST_ASSERT_TRUE(r.sink.aborted);
    TEST_ASSERT_FALSE(r.sink.ended);
}
void test_image_longer_than_signed_is_stopped() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage + "tail");
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("digest_mismatch", result_str(o.result));
    TEST_ASSERT_FALSE(r.sink.ended);
}
void test_truncated_image_is_discarded() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage.substr(0, kImage.size() - 100));
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("digest_mismatch", result_str(o.result));
    TEST_ASSERT_FALSE(r.sink.ended);
}
void test_image_that_cannot_fit_the_slot_is_refused_without_downloading() {
    Rig r;
    r.sink.slot = kImage.size() - 1;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    TEST_ASSERT_EQUAL_STRING("manifest_invalid", result_str(run_update_check(r.env).result));
    TEST_ASSERT_EQUAL_UINT32(1, r.net.requested.size());
}
void test_image_download_failure_aborts_the_install() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.net.replies[kImageUrl].status = Net::Status::kTlsFailed;
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("tls_failed", result_str(o.result));
    TEST_ASSERT_TRUE(r.sink.aborted);
    TEST_ASSERT_FALSE(r.sink.ended);
}
void test_turning_updates_off_mid_download_discards_it() {
    Rig r;
    r.offer(rtest::make_doc(kImage, "1.3.0"));
    r.host_image(kImage);
    r.net.chunk = 500;
    r.net.disable_after_chunks = 3;
    UpdateOutcome o = run_update_check(r.env);
    TEST_ASSERT_EQUAL_STRING("none", result_str(o.result));     // nothing to record
    TEST_ASSERT_FALSE(o.reboot);
    TEST_ASSERT_TRUE(r.sink.aborted);
    TEST_ASSERT_FALSE(r.sink.ended);
}

// ── schedule ───────────────────────────────────────────────────────────────

static const uint32_t MIN = 60u * 1000u, HOUR = 60u * MIN;

void test_no_check_before_ten_minutes_after_boot() {
    Schedule s;
    s.start(0);
    s.set_enabled(true, 5 * 1000);                    // turned on 5 s after boot
    TEST_ASSERT_FALSE(s.due(9 * MIN + 59000));
    TEST_ASSERT_TRUE(s.due(10 * MIN));
}
void test_enabling_later_waits_a_minute_not_immediate() {
    Schedule s;
    s.start(0);
    s.set_enabled(true, 3 * HOUR);
    TEST_ASSERT_FALSE(s.due(3 * HOUR));
    TEST_ASSERT_FALSE(s.due(3 * HOUR + 59000));
    TEST_ASSERT_TRUE(s.due(3 * HOUR + 60000));
}
void test_disabled_is_never_due() {
    Schedule s;
    s.start(0);
    TEST_ASSERT_FALSE(s.due(100 * HOUR));
    s.set_enabled(true, 0);
    s.set_enabled(false, 20 * MIN);
    TEST_ASSERT_FALSE(s.due(100 * HOUR));
    TEST_ASSERT_EQUAL_UINT32(0, s.remaining(100 * HOUR));
}
void test_success_schedules_24h_with_jitter() {
    Schedule s;
    s.start(0);
    s.set_enabled(true, 0);
    s.on_result(Result::kUpToDate, 10 * MIN, 0);
    TEST_ASSERT_FALSE(s.due(10 * MIN + 21 * HOUR + 59 * MIN));
    TEST_ASSERT_TRUE(s.due(10 * MIN + 26 * HOUR));
    s.on_result(Result::kUpToDate, 0, 2 * HOUR);      // different random, different delay
    TEST_ASSERT_TRUE(s.remaining(0) != next_check_delay_ms(0));
}
void test_failures_back_off_and_success_resets() {
    Schedule s;
    s.start(0);
    s.set_enabled(true, 0);
    s.on_result(Result::kUnreachable, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(15 * MIN, s.remaining(0));
    s.on_result(Result::kUnreachable, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(30 * MIN, s.remaining(0));
    s.on_result(Result::kClockUnset, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(60 * MIN, s.remaining(0));
    TEST_ASSERT_EQUAL_UINT32(3, s.consecutive_failures());
    s.on_result(Result::kUpToDate, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(0, s.consecutive_failures());
    TEST_ASSERT_TRUE(s.remaining(0) >= 22 * HOUR);
}
void test_policy_outcomes_are_not_failures() {
    Result ok[] = {Result::kUpToDate, Result::kInstalled, Result::kDowngradeRefused, Result::kChannelMismatch,
                   Result::kBoardMismatch, Result::kDevBuild, Result::kRolledBack, Result::kNone};
    for (Result r : ok) TEST_ASSERT_FALSE(result_is_failure(r));
    Result bad[] = {Result::kClockUnset, Result::kUnreachable, Result::kNotFound, Result::kTlsFailed,
                    Result::kRedirectRefused, Result::kManifestInvalid, Result::kSignatureInvalid,
                    Result::kDigestMismatch, Result::kWriteFailed, Result::kMemoryWaitGaveUp, Result::kDeferredBusy};
    for (Result r : bad) TEST_ASSERT_TRUE(result_is_failure(r));
}
void test_schedule_survives_millis_wraparound() {
    Schedule s;
    s.start(0xFFFFFFFFu - 5 * MIN);                   // boot just before the 49-day wrap
    s.set_enabled(true, 0xFFFFFFFFu - 5 * MIN);
    TEST_ASSERT_FALSE(s.due(0xFFFFFFFFu - 1000));
    TEST_ASSERT_TRUE(s.due(5 * MIN + 10));            // wrapped past zero, now due
}
void test_disabling_and_reenabling_resets_failures() {
    Schedule s;
    s.start(0);
    s.set_enabled(true, 0);
    s.on_result(Result::kUnreachable, 0, 0);
    s.set_enabled(false, MIN);
    s.set_enabled(true, 2 * HOUR);
    TEST_ASSERT_EQUAL_UINT32(0, s.consecutive_failures());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_manifest_url_is_per_channel_and_board);
    RUN_TEST(test_installs_a_newer_release);
    RUN_TEST(test_up_to_date_downloads_nothing);
    RUN_TEST(test_prerelease_channel_fetches_its_own_manifest);
    RUN_TEST(test_downgrade_is_refused);
    RUN_TEST(test_release_candidate_on_production_is_refused);
    RUN_TEST(test_wrong_board_is_refused);
    RUN_TEST(test_dev_build_never_updates);
    RUN_TEST(test_rolled_back_twice_is_not_retried);
    RUN_TEST(test_rolled_back_once_is_retried);
    RUN_TEST(test_clock_unset_makes_no_connection);
    RUN_TEST(test_busy_defers_the_install_but_still_reports_the_version);
    RUN_TEST(test_unconfirmed_running_image_defers_the_install);
    RUN_TEST(test_install_goes_ahead_once_the_image_is_confirmed);
    RUN_TEST(test_a_second_install_is_not_started_while_one_holds_the_lock);
    RUN_TEST(test_manifest_404);
    RUN_TEST(test_transport_failures_map_to_results);
    RUN_TEST(test_oversize_manifest_is_invalid);
    RUN_TEST(test_bad_signature_never_downloads);
    RUN_TEST(test_manifest_naming_a_foreign_host_is_refused_before_downloading);
    RUN_TEST(test_tampered_image_is_discarded);
    RUN_TEST(test_image_longer_than_signed_is_stopped);
    RUN_TEST(test_truncated_image_is_discarded);
    RUN_TEST(test_image_that_cannot_fit_the_slot_is_refused_without_downloading);
    RUN_TEST(test_image_download_failure_aborts_the_install);
    RUN_TEST(test_turning_updates_off_mid_download_discards_it);
    RUN_TEST(test_no_check_before_ten_minutes_after_boot);
    RUN_TEST(test_enabling_later_waits_a_minute_not_immediate);
    RUN_TEST(test_disabled_is_never_due);
    RUN_TEST(test_success_schedules_24h_with_jitter);
    RUN_TEST(test_failures_back_off_and_success_resets);
    RUN_TEST(test_policy_outcomes_are_not_failures);
    RUN_TEST(test_schedule_survives_millis_wraparound);
    RUN_TEST(test_disabling_and_reenabling_resets_failures);
    return UNITY_END();
}
