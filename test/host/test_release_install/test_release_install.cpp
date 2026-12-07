/* Installer and LAN upload rules — host, no hardware.
 *
 * The signature check is injected (see release_test_util.h); everything else —
 * ordering, digest and size enforcement, board/version policy, and the guarantee
 * that nothing reaches flash before the manifest verifies — is the real code. */
#include <unity.h>
#include <string.h>
#include <string>
#include <vector>
#include <initializer_list>
#include "services/release/install_lock.h"
#include "services/release/installer.h"
#include "services/release/lan_upload.h"
#include "release_test_util.h"

using namespace release;

void setUp() {}
void tearDown() {}

struct MemSink : FlashSink {
    size_t slot = 1024 * 1024;
    bool fail_begin = false, fail_write = false, fail_end = false;
    bool begun = false, ended = false, aborted = false;
    size_t declared = 12345;
    std::string data;
    size_t slot_size() override { return slot; }
    bool begin(size_t total) override { if (fail_begin) return false; begun = true; declared = total; return true; }
    bool write(const uint8_t* p, size_t n) override {
        if (fail_write) return false;
        data.append(reinterpret_cast<const char*>(p), n);
        return true;
    }
    bool end() override { if (fail_end) return false; ended = true; return true; }
    void abort() override { aborted = true; }
};

static const std::string kImage = std::string("\xE9", 1) + std::string(5000, 'F') + "firmware";

static LanUpload::Config cfg(MemSink* sink, const char* running = "1.2.0", bool unsigned_mode = false,
                             const char* board = "crowpanel_21_round") {
    return LanUpload::Config{running, board, rtest::fake_verify, nullptr, sink, unsigned_mode};
}

// Sends a part in chunks of `chunk` bytes.
static void send(LanUpload& u, const char* name, const std::string& body, size_t chunk = 700) {
    u.part_start(name);
    for (size_t i = 0; i < body.size(); i += chunk) {
        size_t n = body.size() - i < chunk ? body.size() - i : chunk;
        u.part_data(reinterpret_cast<const uint8_t*>(body.data()) + i, n);
    }
    u.part_end();
}

static void expect_refused(LanUpload& u, Result want) {
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kRefused);
    TEST_ASSERT_EQUAL_STRING(result_str(want), result_str(u.result()));
    TEST_ASSERT_TRUE(strlen(u.message()) > 0);
}

// ── signed LAN upload ──────────────────────────────────────────────────────

void test_signed_upload_installs() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    send(u, "image", kImage);
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kComplete);
    TEST_ASSERT_TRUE(sink.ended);
    TEST_ASSERT_FALSE(sink.aborted);
    TEST_ASSERT_EQUAL_UINT32(kImage.size(), sink.declared);       // size comes from the signed manifest
    TEST_ASSERT_TRUE(sink.data == kImage);
    TEST_ASSERT_EQUAL_STRING("1.3.0", u.manifest().version);
}

void test_image_without_manifest_is_refused_and_nothing_is_written() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "image", kImage);
    expect_refused(u, Result::kManifestInvalid);
    TEST_ASSERT_FALSE(sink.begun);
    TEST_ASSERT_EQUAL_UINT32(0, sink.data.size());
}

void test_bad_signature_is_refused_before_any_write() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    std::string doc = rtest::make_doc(kImage);
    doc[doc.size() - 5] ^= 1;                                     // tamper with the payload
    send(u, "manifest", doc);
    send(u, "image", kImage);
    expect_refused(u, Result::kSignatureInvalid);
    TEST_ASSERT_FALSE(sink.begun);
    TEST_ASSERT_EQUAL_UINT32(0, sink.data.size());
}

void test_unknown_key_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage, "1.3.0", "crowpanel_21_round", "stranger"));
    send(u, "image", kImage);
    expect_refused(u, Result::kSignatureInvalid);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_digest_mismatch_discards_the_image() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    std::string wrong = kImage;
    wrong[100] ^= 1;
    send(u, "image", wrong);
    expect_refused(u, Result::kDigestMismatch);
    TEST_ASSERT_TRUE(sink.aborted);
    TEST_ASSERT_FALSE(sink.ended);                                // never made bootable
}

void test_image_longer_than_signed_is_stopped() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    send(u, "image", kImage + "extra bytes");
    expect_refused(u, Result::kDigestMismatch);
    TEST_ASSERT_TRUE(sink.aborted);
    TEST_ASSERT_FALSE(sink.ended);
    TEST_ASSERT_TRUE(sink.data.size() <= kImage.size());           // nothing beyond the signed size
}

void test_image_shorter_than_signed_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    send(u, "image", kImage.substr(0, kImage.size() - 10));
    expect_refused(u, Result::kDigestMismatch);
    TEST_ASSERT_FALSE(sink.ended);
}

void test_signed_downgrade_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink, "1.3.0"));
    send(u, "manifest", rtest::make_doc(kImage, "1.2.0"));
    send(u, "image", kImage);
    expect_refused(u, Result::kDowngradeRefused);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_same_version_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink, "v1.3.0"));
    send(u, "manifest", rtest::make_doc(kImage, "1.3.0"));
    send(u, "image", kImage);
    expect_refused(u, Result::kUpToDate);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_release_candidate_below_its_release_is_a_downgrade() {
    MemSink sink;
    LanUpload u(cfg(&sink, "1.3.0"));
    send(u, "manifest", rtest::make_doc(kImage, "1.3.0-rc.2"));
    send(u, "image", kImage);
    expect_refused(u, Result::kDowngradeRefused);
}

void test_signed_release_onto_a_development_build_is_accepted() {
    const char* dev[] = {"v1.2.0-5-g1a2b3c4", "1.2.0-dirty", "unknown", "5bafb48"};
    for (const char* d : dev) {
        MemSink sink;
        LanUpload u(cfg(&sink, d));
        send(u, "manifest", rtest::make_doc(kImage, "1.0.0"));
        send(u, "image", kImage);
        TEST_ASSERT_TRUE_MESSAGE(u.finish() == LanUpload::Status::kComplete, d);
        TEST_ASSERT_TRUE(sink.ended);
    }
}

void test_channel_does_not_apply_over_the_lan() {
    MemSink sink;
    LanUpload u(cfg(&sink, "1.2.0"));
    send(u, "manifest", rtest::make_doc(kImage, "1.3.0-rc.1"));   // a prerelease, LAN has no channel
    send(u, "image", kImage);
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kComplete);
}

void test_wrong_board_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage, "1.3.0", "ref_rect_stub"));
    send(u, "image", kImage);
    expect_refused(u, Result::kBoardMismatch);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_image_larger_than_the_slot_is_refused() {
    MemSink sink;
    sink.slot = kImage.size() - 1;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    send(u, "image", kImage);
    expect_refused(u, Result::kManifestInvalid);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_oversize_manifest_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", std::string(kMaxManifestBytes + 100, 'a'));
    send(u, "image", kImage);
    expect_refused(u, Result::kManifestInvalid);
    TEST_ASSERT_FALSE(sink.begun);
}

void test_flash_failures_are_reported() {
    {
        MemSink sink;
        sink.fail_begin = true;
        LanUpload u(cfg(&sink));
        send(u, "manifest", rtest::make_doc(kImage));
        send(u, "image", kImage);
        expect_refused(u, Result::kWriteFailed);
    }
    {
        MemSink sink;
        sink.fail_write = true;
        LanUpload u(cfg(&sink));
        send(u, "manifest", rtest::make_doc(kImage));
        send(u, "image", kImage);
        expect_refused(u, Result::kWriteFailed);
        TEST_ASSERT_TRUE(sink.aborted);
    }
    {
        MemSink sink;
        sink.fail_end = true;
        LanUpload u(cfg(&sink));
        send(u, "manifest", rtest::make_doc(kImage));
        send(u, "image", kImage);
        expect_refused(u, Result::kWriteFailed);
    }
}

void test_aborted_upload_discards_the_partial_image() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    u.part_start("image");
    u.part_data(reinterpret_cast<const uint8_t*>(kImage.data()), 1000);
    u.abort();
    TEST_ASSERT_TRUE(sink.aborted);
    TEST_ASSERT_FALSE(sink.ended);
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kRefused);
}

void test_nothing_sent_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    expect_refused(u, Result::kManifestInvalid);
    MemSink sink2;
    LanUpload u2(cfg(&sink2));
    send(u2, "manifest", rtest::make_doc(kImage));                // manifest but no image
    expect_refused(u2, Result::kManifestInvalid);
}

void test_first_failure_is_the_one_reported() {
    MemSink sink;
    LanUpload u(cfg(&sink, "1.3.0"));
    send(u, "manifest", rtest::make_doc(kImage, "1.2.0"));         // downgrade
    send(u, "image", kImage);                                      // would also be refused
    expect_refused(u, Result::kDowngradeRefused);
}

void test_duplicate_manifest_or_image_is_refused() {
    MemSink sink;
    LanUpload u(cfg(&sink));
    send(u, "manifest", rtest::make_doc(kImage));
    send(u, "manifest", rtest::make_doc(kImage));
    expect_refused(u, Result::kManifestInvalid);
}

void test_chunk_boundaries_do_not_matter() {
    for (size_t chunk : {1u, 7u, 64u, 1460u, 99999u}) {
        MemSink sink;
        LanUpload u(cfg(&sink));
        send(u, "manifest", rtest::make_doc(kImage), chunk);
        send(u, "image", kImage, chunk);
        TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kComplete);
        TEST_ASSERT_TRUE(sink.data == kImage);
    }
}

// ── unsigned mode ──────────────────────────────────────────────────────────

void test_unsigned_mode_flashes_a_bare_image() {
    MemSink sink;
    LanUpload u(cfg(&sink, "1.9.0", true));
    send(u, "firmware", kImage);                                   // any part name
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kComplete);
    TEST_ASSERT_TRUE(sink.ended);
    TEST_ASSERT_EQUAL_UINT32(0, sink.declared);                    // size unknown
    TEST_ASSERT_TRUE(sink.data == kImage);
}

void test_unsigned_mode_allows_a_downgrade() {
    MemSink sink;
    LanUpload u(cfg(&sink, "9.9.9", true));
    send(u, "image", kImage);
    TEST_ASSERT_TRUE(u.finish() == LanUpload::Status::kComplete);
}

void test_unsigned_mode_failures() {
    MemSink sink;
    sink.fail_write = true;
    LanUpload u(cfg(&sink, "1.0.0", true));
    send(u, "image", kImage);
    expect_refused(u, Result::kWriteFailed);
    TEST_ASSERT_TRUE(sink.aborted);

    MemSink sink2;
    LanUpload u2(cfg(&sink2, "1.0.0", true));
    expect_refused(u2, Result::kManifestInvalid);                  // nothing sent
}

void test_signed_mode_never_accepts_a_bare_image() {
    // The default mode is the safe one: a bare image is refused, not flashed.
    MemSink sink;
    LanUpload u(cfg(&sink, "1.0.0", false));
    send(u, "firmware", kImage);
    expect_refused(u, Result::kManifestInvalid);
    TEST_ASSERT_FALSE(sink.begun);
}

// ── Installer directly ─────────────────────────────────────────────────────

static Manifest manifest_for(const std::string& image) {
    Manifest m;
    memset(&m, 0, sizeof(m));
    strcpy(m.version, "1.3.0");
    strcpy(m.board, "b");
    strcpy(m.url, "https://github.com/x");
    m.size = static_cast<uint32_t>(image.size());
    strcpy(m.sha256, rtest::sha256_hex(image).c_str());
    return m;
}

// ── one install at a time / unconfirmed running image ─────────────────────

struct LockSink : MemSink {
    bool held = false;
    bool begin(size_t total) override {
        if (!install_lock::try_acquire()) return false;
        held = true;
        return MemSink::begin(total);
    }
    bool end() override { bool ok = MemSink::end(); if (held) { install_lock::release(); held = false; } return ok; }
    void abort() override { MemSink::abort(); if (held) { install_lock::release(); held = false; } }
};

void test_install_lock_is_exclusive() {
    TEST_ASSERT_TRUE(install_lock::try_acquire());
    TEST_ASSERT_TRUE(install_lock::held());
    TEST_ASSERT_FALSE(install_lock::try_acquire());
    install_lock::release();
    TEST_ASSERT_FALSE(install_lock::held());
    TEST_ASSERT_TRUE(install_lock::try_acquire());
    install_lock::release();
}
void test_second_upload_is_refused_while_another_is_installing() {
    LockSink a, b;
    LanUpload first(cfg(&a));
    LanUpload second(cfg(&b));
    send(first, "manifest", rtest::make_doc(kImage));
    first.part_start("image");                                  // first now holds the lock
    send(second, "manifest", rtest::make_doc(kImage));
    send(second, "image", kImage);
    expect_refused(second, Result::kWriteFailed);
    TEST_ASSERT_FALSE(b.begun);
    first.part_data(reinterpret_cast<const uint8_t*>(kImage.data()), kImage.size());
    first.part_end();
    TEST_ASSERT_TRUE(first.finish() == LanUpload::Status::kComplete);
    TEST_ASSERT_FALSE(install_lock::held());                    // released when the install finished
}
void test_lock_is_released_when_an_upload_is_discarded() {
    LockSink a;
    LanUpload u(cfg(&a));
    send(u, "manifest", rtest::make_doc(kImage));
    u.part_start("image");
    u.abort();
    TEST_ASSERT_FALSE(install_lock::held());
    LockSink c;
    LanUpload again(cfg(&c));
    send(again, "manifest", rtest::make_doc(kImage));
    send(again, "image", kImage);
    TEST_ASSERT_TRUE(again.finish() == LanUpload::Status::kComplete);
}
void test_unconfirmed_running_image_refuses_every_upload_mode() {
    for (bool unsigned_mode : {false, true}) {
        MemSink sink;
        LanUpload::Config c = cfg(&sink, "1.2.0", unsigned_mode);
        c.image_pending = true;
        LanUpload u(c);
        if (unsigned_mode) send(u, "image", kImage);
        else { send(u, "manifest", rtest::make_doc(kImage)); send(u, "image", kImage); }
        expect_refused(u, Result::kDeferredBusy);
        TEST_ASSERT_FALSE(sink.begun);                          // the rollback target is untouched
        TEST_ASSERT_EQUAL_UINT32(0, sink.data.size());
    }
}

void test_installer_rejects_use_before_begin() {
    Installer inst;
    uint8_t b = 0;
    TEST_ASSERT_TRUE(inst.feed(&b, 1) != Result::kNone);
    TEST_ASSERT_TRUE(inst.finish() != Result::kNone);
}

void test_installer_failure_sticks() {
    MemSink sink;
    Installer inst;
    Manifest m = manifest_for(kImage);
    TEST_ASSERT_TRUE(inst.begin(m, &sink) == Result::kNone);
    std::string too_much = kImage + "x";
    TEST_ASSERT_TRUE(inst.feed(reinterpret_cast<const uint8_t*>(too_much.data()), too_much.size()) == Result::kDigestMismatch);
    TEST_ASSERT_TRUE(inst.feed(reinterpret_cast<const uint8_t*>("a"), 1) == Result::kDigestMismatch);
    TEST_ASSERT_TRUE(inst.finish() == Result::kDigestMismatch);
    TEST_ASSERT_FALSE(sink.ended);
}

void test_installer_end_is_only_called_after_the_digest_checks() {
    MemSink sink;
    Installer inst;
    TEST_ASSERT_TRUE(inst.begin(manifest_for(kImage), &sink) == Result::kNone);
    TEST_ASSERT_TRUE(inst.feed(reinterpret_cast<const uint8_t*>(kImage.data()), kImage.size()) == Result::kNone);
    TEST_ASSERT_FALSE(sink.ended);                                 // fully received but not yet bootable
    TEST_ASSERT_TRUE(inst.finish() == Result::kNone);
    TEST_ASSERT_TRUE(sink.ended);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_signed_upload_installs);
    RUN_TEST(test_image_without_manifest_is_refused_and_nothing_is_written);
    RUN_TEST(test_bad_signature_is_refused_before_any_write);
    RUN_TEST(test_unknown_key_is_refused);
    RUN_TEST(test_digest_mismatch_discards_the_image);
    RUN_TEST(test_image_longer_than_signed_is_stopped);
    RUN_TEST(test_image_shorter_than_signed_is_refused);
    RUN_TEST(test_signed_downgrade_is_refused);
    RUN_TEST(test_same_version_is_refused);
    RUN_TEST(test_release_candidate_below_its_release_is_a_downgrade);
    RUN_TEST(test_signed_release_onto_a_development_build_is_accepted);
    RUN_TEST(test_channel_does_not_apply_over_the_lan);
    RUN_TEST(test_wrong_board_is_refused);
    RUN_TEST(test_image_larger_than_the_slot_is_refused);
    RUN_TEST(test_oversize_manifest_is_refused);
    RUN_TEST(test_flash_failures_are_reported);
    RUN_TEST(test_install_lock_is_exclusive);
    RUN_TEST(test_second_upload_is_refused_while_another_is_installing);
    RUN_TEST(test_lock_is_released_when_an_upload_is_discarded);
    RUN_TEST(test_unconfirmed_running_image_refuses_every_upload_mode);
    RUN_TEST(test_aborted_upload_discards_the_partial_image);
    RUN_TEST(test_nothing_sent_is_refused);
    RUN_TEST(test_first_failure_is_the_one_reported);
    RUN_TEST(test_duplicate_manifest_or_image_is_refused);
    RUN_TEST(test_chunk_boundaries_do_not_matter);
    RUN_TEST(test_unsigned_mode_flashes_a_bare_image);
    RUN_TEST(test_unsigned_mode_allows_a_downgrade);
    RUN_TEST(test_unsigned_mode_failures);
    RUN_TEST(test_signed_mode_never_accepts_a_bare_image);
    RUN_TEST(test_installer_rejects_use_before_begin);
    RUN_TEST(test_installer_failure_sticks);
    RUN_TEST(test_installer_end_is_only_called_after_the_digest_checks);
    return UNITY_END();
}
