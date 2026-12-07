#pragma once

#include <stdint.h>
#include <stddef.h>
#include "installer.h"
#include "manifest.h"
#include "policy.h"
#include "result.h"

// Rules for a firmware upload over the LAN endpoint (POST /update), independent
// of the web server. The caller feeds it the multipart parts as they arrive.
//
// Default (signed) mode: a "manifest" part first, then an "image" part. The
// manifest signature, board and version rules are applied before a single flash
// byte is written, then the image goes through the same Installer as an online
// update (exact size and SHA-256).
//
// Unsigned mode (explicitly requested): one image part, written as-is with no
// signature, version or digest checks. The caller has already authenticated the
// OTA password in both modes.
namespace release {

class LanUpload {
public:
    struct Config {
        const char* running_version;
        const char* running_board;
        VerifyFn    verify;
        void*       verify_ctx;
        FlashSink*  sink;
        bool        unsigned_mode;
        bool        image_pending = false;   // the running image is not yet confirmed
    };

    enum class Status : uint8_t {
        kPending,    // nothing wrong so far, not complete
        kComplete,   // image installed and bootable
        kRefused,    // refused or failed; see result()/message()
    };

    explicit LanUpload(const Config& cfg);

    void part_start(const char* field_name);
    void part_data(const uint8_t* data, size_t len);
    void part_end();
    // The connection dropped or the request was malformed mid-upload.
    void abort();

    // Call after the last part: kComplete only if the image is installed.
    Status finish();

    Status status() const { return status_; }
    Result result() const { return result_; }
    // Short human-readable reason for a refusal (stable text, safe to return in
    // an HTTP 400 body).
    const char* message() const { return message_; }
    // The verified manifest in signed mode (valid once the manifest part passed).
    const Manifest& manifest() const { return manifest_; }
    bool signed_mode() const { return !cfg_.unsigned_mode; }
    // True once flash writes have begun, until the upload ends.
    bool writing() const { return writing_; }

private:
    enum class Part : uint8_t { kNone, kManifest, kImage, kIgnored };

    void refuse(Result r, const char* msg);

    Config    cfg_;
    Status    status_  = Status::kPending;
    Result    result_  = Result::kNone;
    const char* message_ = "";
    Part      part_    = Part::kNone;
    bool      have_manifest_ = false;
    bool      image_seen_    = false;
    bool      writing_       = false;
    uint8_t   mbuf_[kMaxManifestBytes];
    size_t    mlen_    = 0;
    bool      moverflow_ = false;
    Manifest  manifest_;
    Installer installer_;
};

}  // namespace release
