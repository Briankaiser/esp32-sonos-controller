#pragma once

#include <stdint.h>
#include <stddef.h>
#include "result.h"

// Signed release manifest (spec: release-update "Manifest Is Verified Before It
// Is Trusted"; release-publishing "Signed Manifest Format"). Pure parsing and
// ordering of checks — the actual ECDSA verification is injected, so this module
// is host-testable and the device supplies an mbedTLS verifier.
//
// Document layout (UTF-8, at most kMaxManifestBytes):
//
//   opensonos-manifest 1 <key_id> <base64 DER ECDSA signature>\n
//   {"schema":1,"version":"1.3.0","board":"crowpanel_21_round",
//    "url":"https://...","size":1234567,"sha256":"<64 lowercase hex>"}
//
// The signature (ECDSA P-256 / SHA-256) is over the payload: every byte after the
// first '\n', exactly as published. The payload is parsed only after it verifies.
// The payload must be a flat JSON object whose values are strings (no escapes)
// or non-negative integers.
namespace release {

constexpr size_t kMaxManifestBytes = 4096;
constexpr size_t kMaxSignatureBytes = 80;   // DER P-256 signatures are <= 72
constexpr int    kManifestSchema   = 1;

struct Manifest {
    char     version[24];
    char     board[32];
    char     url[384];
    uint32_t size;
    char     sha256[65];   // lowercase hex, NUL-terminated
};

// Returns true when the signature over `payload` verifies under the trusted key
// named `key_id`. Returns false for an unknown key id as well as a bad signature.
using VerifyFn = bool (*)(void* ctx, const char* key_id,
                          const uint8_t* payload, size_t payload_len,
                          const uint8_t* sig, size_t sig_len);

// Verifies `doc`, then parses its payload into *out.
// Returns Result::kNone on success; otherwise kManifestInvalid (oversize,
// malformed header, unknown schema, missing or bad field) or kSignatureInvalid.
// The signature is checked before the payload is parsed; *out is only written
// on success.
Result parse_signed(const uint8_t* doc, size_t len, VerifyFn verify, void* ctx,
                    Manifest* out);

// Standard base64 (with '=' padding) decode. Returns decoded length, or -1 on
// invalid input or if the output would exceed `cap`.
int base64_decode(const char* in, size_t in_len, uint8_t* out, size_t cap);

}  // namespace release
