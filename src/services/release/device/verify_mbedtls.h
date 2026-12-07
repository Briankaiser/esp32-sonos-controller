#pragma once

#include <stdint.h>
#include <stddef.h>

// Device-side signature verification for release manifests: ECDSA P-256 over the
// SHA-256 of the payload, checked against the trusted keys compiled into the
// firmware (scripts/embed_keys.py). Matches release::VerifyFn.
namespace release {

// True only if `key_id` names an embedded trusted key and `sig` (DER) verifies
// over `payload` under it. An unknown key id, a malformed signature and a bad
// signature are all just false.
bool verify_with_trusted_keys(void* ctx, const char* key_id,
                              const uint8_t* payload, size_t payload_len,
                              const uint8_t* sig, size_t sig_len);

}  // namespace release
