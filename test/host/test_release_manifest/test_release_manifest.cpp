/* Signed manifest parsing — host, no hardware.
 *
 * ECDSA verification is injected, so these tests use a stand-in verifier whose
 * "signature" is a checksum of the payload bytes. That exercises everything this
 * module owns: header parsing, base64, ordering (verify before parse), key-id
 * handling, size limits and payload validation. The real P-256 verification is
 * covered by the Python signer/verifier tests and, on a device, by the mbedTLS
 * verifier. */
#include <unity.h>
#include <string.h>
#include <string>
#include <vector>
#include "services/release/manifest.h"

using namespace release;

void setUp() {}
void tearDown() {}

// ── stand-in "signature" ───────────────────────────────────────────────────

static std::vector<uint8_t> fake_sig(const std::string& payload) {
    uint32_t h = 2166136261u;
    for (unsigned char c : payload) { h ^= c; h *= 16777619u; }
    std::vector<uint8_t> s(8);
    for (int i = 0; i < 8; ++i) s[i] = static_cast<uint8_t>((h >> ((i % 4) * 8)) ^ (i * 31));
    return s;
}

static std::string b64(const std::vector<uint8_t>& in) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    for (; i + 2 < in.size(); i += 3) {
        uint32_t w = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2];
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += T[(w >> 6) & 63]; out += T[w & 63];
    }
    if (i + 1 == in.size()) {
        uint32_t w = in[i] << 16;
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += "==";
    } else if (i + 2 == in.size()) {
        uint32_t w = (in[i] << 16) | (in[i + 1] << 8);
        out += T[w >> 18]; out += T[(w >> 12) & 63]; out += T[(w >> 6) & 63]; out += '=';
    }
    return out;
}

struct Ctx { int calls = 0; };

static bool fake_verify(void* ctx, const char* key_id, const uint8_t* payload, size_t plen,
                        const uint8_t* sig, size_t slen) {
    static_cast<Ctx*>(ctx)->calls++;
    if (strcmp(key_id, "primary") != 0 && strcmp(key_id, "backup") != 0) return false;
    std::vector<uint8_t> want = fake_sig(std::string(reinterpret_cast<const char*>(payload), plen));
    return slen == want.size() && memcmp(sig, want.data(), slen) == 0;
}

static const char* kGoodPayload =
    "{\"schema\":1,\"version\":\"1.3.0\",\"board\":\"crowpanel_21_round\","
    "\"url\":\"https://github.com/Briankaiser/esp32-sonos-controller/releases/download/v1.3.0/"
    "opensonos-crowpanel_21_round-1.3.0.bin\",\"size\":1234567,"
    "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}";

static std::string doc(const std::string& payload, const char* key_id = "primary") {
    return std::string("opensonos-manifest 1 ") + key_id + " " + b64(fake_sig(payload)) + "\n" + payload;
}

static Result parse(const std::string& d, Manifest* m = nullptr, Ctx* ctx = nullptr) {
    Ctx local;
    Manifest tmp;
    return parse_signed(reinterpret_cast<const uint8_t*>(d.data()), d.size(), fake_verify,
                        ctx ? ctx : &local, m ? m : &tmp);
}

// A document whose payload differs from the one that was signed.
static std::string signed_for(const std::string& signed_payload, const std::string& actual_payload) {
    return std::string("opensonos-manifest 1 primary ") + b64(fake_sig(signed_payload)) + "\n" + actual_payload;
}

// Replaces the first occurrence of `from` in the good payload.
static std::string payload_with(const char* from, const std::string& to) {
    std::string p = kGoodPayload;
    size_t at = p.find(from);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, from);
    p.replace(at, strlen(from), to);
    return p;
}

// ── base64 ─────────────────────────────────────────────────────────────────

void test_base64_round_trips_all_lengths() {
    for (size_t n = 1; n <= 40; ++n) {
        std::vector<uint8_t> in(n);
        for (size_t i = 0; i < n; ++i) in[i] = static_cast<uint8_t>(i * 37 + n);
        std::string enc = b64(in);
        uint8_t out[64];
        int got = base64_decode(enc.data(), enc.size(), out, sizeof(out));
        TEST_ASSERT_EQUAL_INT(static_cast<int>(n), got);
        TEST_ASSERT_EQUAL_MEMORY(in.data(), out, n);
    }
}
void test_base64_rejects_bad_input() {
    uint8_t out[16];
    const char* bad[] = {"", "abc", "ab=c", "a===", "====", "ab!d", "YWJj=A==", "YQ=a", "YW Jj"};
    for (const char* s : bad) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(-1, base64_decode(s, strlen(s), out, sizeof(out)), s);
    }
    TEST_ASSERT_EQUAL_INT(-1, base64_decode("YWJjZGVmZ2hpamts", 16, out, 4));  // too small
}

// ── happy path ─────────────────────────────────────────────────────────────

void test_good_manifest_parses() {
    Manifest m;
    Ctx ctx;
    TEST_ASSERT_TRUE(parse(doc(kGoodPayload), &m, &ctx) == Result::kNone);
    TEST_ASSERT_EQUAL_INT(1, ctx.calls);
    TEST_ASSERT_EQUAL_STRING("1.3.0", m.version);
    TEST_ASSERT_EQUAL_STRING("crowpanel_21_round", m.board);
    TEST_ASSERT_EQUAL_UINT32(1234567, m.size);
    TEST_ASSERT_EQUAL_STRING("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", m.sha256);
    TEST_ASSERT_TRUE(strncmp(m.url, "https://github.com/", 19) == 0);
}
void test_backup_key_is_accepted() {
    TEST_ASSERT_TRUE(parse(doc(kGoodPayload, "backup")) == Result::kNone);
}
void test_whitespace_and_key_order_are_tolerated() {
    std::string p = "{ \"sha256\" : \"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\n"
                    "  \"size\": 10, \"url\": \"https://github.com/x\", \"board\": \"b\",\n"
                    "  \"version\": \"v2.0.0-rc.1\", \"schema\": 1 }\n";
    Manifest m;
    TEST_ASSERT_TRUE(parse(doc(p), &m) == Result::kNone);
    TEST_ASSERT_EQUAL_STRING("v2.0.0-rc.1", m.version);
}
void test_unknown_extra_keys_are_ignored() {
    std::string p = payload_with("\"schema\":1,", "\"schema\":1,\"note\":\"hi\",\"build\":42,");
    TEST_ASSERT_TRUE(parse(doc(p)) == Result::kNone);
}

// ── signature ──────────────────────────────────────────────────────────────

void test_any_payload_byte_changed_breaks_the_signature() {
    const std::string good = kGoodPayload;
    for (size_t i = 0; i < good.size(); ++i) {
        std::string tampered = good;
        tampered[i] = static_cast<char>(tampered[i] ^ 0x01);
        TEST_ASSERT_TRUE_MESSAGE(parse(signed_for(good, tampered)) == Result::kSignatureInvalid,
                                 "a changed payload byte must fail verification");
    }
}
void test_signature_is_checked_before_the_payload_is_parsed() {
    // Garbage payload + bad signature must report the signature, not the parse error.
    TEST_ASSERT_TRUE(parse(signed_for("{}", "not json at all")) == Result::kSignatureInvalid);
    // Garbage payload + good signature is a manifest error.
    TEST_ASSERT_TRUE(parse(doc("not json at all")) == Result::kManifestInvalid);
}
void test_unknown_key_id_is_signature_invalid() {
    TEST_ASSERT_TRUE(parse(doc(kGoodPayload, "stranger")) == Result::kSignatureInvalid);
}
void test_relabeled_version_or_board_or_url_fails() {
    const std::string good = kGoodPayload;
    TEST_ASSERT_TRUE(parse(signed_for(good, payload_with("1.3.0\"", "1.9.9\""))) == Result::kSignatureInvalid);
    TEST_ASSERT_TRUE(parse(signed_for(good, payload_with("crowpanel_21_round\",", "ref_rect_stub\","))) == Result::kSignatureInvalid);
    TEST_ASSERT_TRUE(parse(signed_for(good, payload_with("github.com", "evil.com"))) == Result::kSignatureInvalid);
    TEST_ASSERT_TRUE(parse(signed_for(good, payload_with("\"schema\":1", "\"schema\":2"))) == Result::kSignatureInvalid);
}
void test_verifier_is_not_called_for_a_malformed_header() {
    Ctx ctx;
    TEST_ASSERT_TRUE(parse("garbage without newline", nullptr, &ctx) == Result::kManifestInvalid);
    TEST_ASSERT_EQUAL_INT(0, ctx.calls);
}

// ── header ─────────────────────────────────────────────────────────────────

void test_header_must_be_well_formed() {
    std::string p = kGoodPayload;
    std::string sig = b64(fake_sig(p));
    const std::string bad[] = {
        "opensonos-manifest 2 primary " + sig + "\n" + p,       // unknown format
        "opensonos-manifestX 1 primary " + sig + "\n" + p,
        "opensonos-manifest 1 " + sig + "\n" + p,               // no key id
        "opensonos-manifest 1 PRIMARY " + sig + "\n" + p,       // upper case id
        "opensonos-manifest 1 primary \n" + p,                  // empty signature
        "opensonos-manifest 1 primary !!!!\n" + p,              // bad base64
        "opensonos-manifest 1 primary " + sig + "\n",           // empty payload
        "opensonos-manifest 1 averyveryverylongkeyid " + sig + "\n" + p,
        "opensonos-manifest 1 primary " + sig + " " + p,        // newline missing
        std::string("opensonos-manifest 1 ") + "primary " + b64(std::vector<uint8_t>(90, 1)) + "\n" + p,  // sig too long
    };
    for (const std::string& d : bad) {
        TEST_ASSERT_TRUE_MESSAGE(parse(d) == Result::kManifestInvalid, d.substr(0, 40).c_str());
    }
}

// ── size limit ─────────────────────────────────────────────────────────────

void test_oversize_document_is_refused() {
    std::string p = payload_with("\"schema\":1,", "\"schema\":1,\"pad\":\"" + std::string(5000, 'a') + "\",");
    std::string d = doc(p);
    TEST_ASSERT_TRUE(d.size() > kMaxManifestBytes);
    Ctx ctx;
    TEST_ASSERT_TRUE(parse(d, nullptr, &ctx) == Result::kManifestInvalid);
    TEST_ASSERT_EQUAL_INT(0, ctx.calls);
}
void test_document_at_the_limit_is_accepted() {
    std::string base = doc(payload_with("\"schema\":1,", "\"schema\":1,\"pad\":\"\","));
    size_t room = kMaxManifestBytes - base.size();
    std::string p = payload_with("\"schema\":1,", "\"schema\":1,\"pad\":\"" + std::string(room, 'a') + "\",");
    std::string d = doc(p);
    TEST_ASSERT_EQUAL_UINT32(kMaxManifestBytes, d.size());
    TEST_ASSERT_TRUE(parse(d) == Result::kNone);
}

// ── payload validation (validly signed, bad content) ───────────────────────

static void expect_invalid(const std::string& payload) {
    TEST_ASSERT_TRUE_MESSAGE(parse(doc(payload)) == Result::kManifestInvalid, payload.c_str());
}

void test_unknown_schema() {
    expect_invalid(payload_with("\"schema\":1", "\"schema\":2"));
    expect_invalid(payload_with("\"schema\":1", "\"schema\":0"));
}
void test_missing_fields() {
    const char* fields[] = {"\"schema\":1,", "\"version\":\"1.3.0\",", "\"board\":\"crowpanel_21_round\",",
                            ",\"size\":1234567", ",\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\""};
    for (const char* f : fields) expect_invalid(payload_with(f, ""));
    std::string p = kGoodPayload;
    size_t u = p.find("\"url\":");
    size_t e = p.find(",\"size\"");
    p.erase(u, e - u + 1);
    expect_invalid(p);
}
void test_bad_version() {
    expect_invalid(payload_with("1.3.0\"", "latest\""));
    expect_invalid(payload_with("1.3.0\"", "1.3.0-5-gabc\""));
    expect_invalid(payload_with("1.3.0\"", "\""));
}
void test_bad_url() {
    expect_invalid(payload_with("https://github.com", "http://github.com"));
    expect_invalid(payload_with("https://github.com", "ftp://github.com"));
    expect_invalid(payload_with("\"url\":\"https://github.com", "\"url\":\"https://"));
}
void test_bad_size() {
    expect_invalid(payload_with("1234567", "0"));
    expect_invalid(payload_with("1234567", "-5"));
    expect_invalid(payload_with("1234567", "99999999999"));
    expect_invalid(payload_with("1234567", "\"1234567\""));
    expect_invalid(payload_with("1234567", "12.5"));
}
void test_bad_sha256() {
    expect_invalid(payload_with("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", "abc"));
    expect_invalid(payload_with("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
                                "0123456789ABCDEF0123456789abcdef0123456789abcdef0123456789abcdef"));
    expect_invalid(payload_with("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
                                "g123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"));
}
void test_malformed_json() {
    expect_invalid("");
    expect_invalid("{}");
    expect_invalid("[]");
    expect_invalid(std::string(kGoodPayload) + "x");
    expect_invalid(std::string(kGoodPayload) + "{}");
    expect_invalid(payload_with("\"schema\":1,", "\"schema\":1,\"schema\":1,"));          // duplicate
    expect_invalid(payload_with("\"version\":\"1.3.0\"", "\"version\":\"1.\\u0033.0\""));  // escape
    expect_invalid(payload_with("\"schema\":1,", "\"schema\":1,\"x\":true,"));              // non string/int
    expect_invalid(payload_with("\"schema\":1,", "\"schema\":1,\"x\":{},"));
    expect_invalid(payload_with("\"schema\":1,", "\"schema\":1,\"x\":null,"));
    expect_invalid(kGoodPayload + std::string(","));
    expect_invalid(std::string(kGoodPayload).substr(0, strlen(kGoodPayload) - 1));         // no closing brace
}
void test_failure_does_not_write_output() {
    Manifest m;
    memset(&m, 0x5a, sizeof(m));
    TEST_ASSERT_TRUE(parse(doc(payload_with("1.3.0\"", "x\"")), &m) == Result::kManifestInvalid);
    TEST_ASSERT_EQUAL_UINT8(0x5a, reinterpret_cast<uint8_t*>(&m)[0]);
    TEST_ASSERT_EQUAL_UINT8(0x5a, reinterpret_cast<uint8_t*>(&m)[sizeof(m) - 1]);
}
void test_null_and_empty_inputs() {
    Manifest m;
    Ctx ctx;
    TEST_ASSERT_TRUE(parse_signed(nullptr, 10, fake_verify, &ctx, &m) == Result::kManifestInvalid);
    TEST_ASSERT_TRUE(parse_signed(reinterpret_cast<const uint8_t*>("x"), 0, fake_verify, &ctx, &m) == Result::kManifestInvalid);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_base64_round_trips_all_lengths);
    RUN_TEST(test_base64_rejects_bad_input);
    RUN_TEST(test_good_manifest_parses);
    RUN_TEST(test_backup_key_is_accepted);
    RUN_TEST(test_whitespace_and_key_order_are_tolerated);
    RUN_TEST(test_unknown_extra_keys_are_ignored);
    RUN_TEST(test_any_payload_byte_changed_breaks_the_signature);
    RUN_TEST(test_signature_is_checked_before_the_payload_is_parsed);
    RUN_TEST(test_unknown_key_id_is_signature_invalid);
    RUN_TEST(test_relabeled_version_or_board_or_url_fails);
    RUN_TEST(test_verifier_is_not_called_for_a_malformed_header);
    RUN_TEST(test_header_must_be_well_formed);
    RUN_TEST(test_oversize_document_is_refused);
    RUN_TEST(test_document_at_the_limit_is_accepted);
    RUN_TEST(test_unknown_schema);
    RUN_TEST(test_missing_fields);
    RUN_TEST(test_bad_version);
    RUN_TEST(test_bad_url);
    RUN_TEST(test_bad_size);
    RUN_TEST(test_bad_sha256);
    RUN_TEST(test_malformed_json);
    RUN_TEST(test_failure_does_not_write_output);
    RUN_TEST(test_null_and_empty_inputs);
    return UNITY_END();
}
