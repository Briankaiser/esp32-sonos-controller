#include "verify_mbedtls.h"

#include <string.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>

#include "../trusted_keys_generated.h"

namespace release {

bool verify_with_trusted_keys(void* /*ctx*/, const char* key_id,
                              const uint8_t* payload, size_t payload_len,
                              const uint8_t* sig, size_t sig_len) {
    if (!key_id || !payload || !sig || sig_len == 0) return false;

    const TrustedKey* key = nullptr;
    for (unsigned i = 0; i < kTrustedKeyCount; ++i) {
        if (strcmp(kTrustedKeys[i].id, key_id) == 0) { key = &kTrustedKeys[i]; break; }
    }
    if (!key) return false;

    uint8_t hash[32];
    if (mbedtls_sha256(payload, payload_len, hash, 0 /* SHA-256, not 224 */) != 0) return false;

    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = false;
    if (mbedtls_pk_parse_public_key(&pk, key->spki, sizeof(key->spki)) == 0) {
        ok = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, sig_len) == 0;
    }
    mbedtls_pk_free(&pk);
    return ok;
}

}  // namespace release
