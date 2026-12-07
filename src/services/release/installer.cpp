#include "installer.h"

#include <string.h>

namespace release {

Result Installer::fail(Result r) {
    if (active_ && sink_) sink_->abort();
    active_ = false;
    failure_ = r;
    return r;
}

Result Installer::begin(const Manifest& m, FlashSink* sink) {
    sink_ = sink;
    m_ = m;
    sha_.reset();
    received_ = 0;
    failure_ = Result::kNone;
    active_ = false;
    if (!sink || m.size == 0 || m.size > sink->slot_size()) return failure_ = Result::kManifestInvalid;
    if (!sink->begin(m.size)) return failure_ = Result::kWriteFailed;
    active_ = true;
    return Result::kNone;
}

Result Installer::feed(const uint8_t* data, size_t len) {
    if (failure_ != Result::kNone) return failure_;
    if (!active_) return Result::kWriteFailed;
    if (len == 0) return Result::kNone;
    if (received_ + len > m_.size) return fail(Result::kDigestMismatch);   // longer than signed
    if (!sink_->write(data, len)) return fail(Result::kWriteFailed);
    sha_.update(data, len);
    received_ += len;
    return Result::kNone;
}

Result Installer::finish() {
    if (failure_ != Result::kNone) return failure_;
    if (!active_) return Result::kWriteFailed;
    if (received_ != m_.size) return fail(Result::kDigestMismatch);        // shorter than signed
    char hex[65];
    sha_.final_hex(hex);
    if (strcmp(hex, m_.sha256) != 0) return fail(Result::kDigestMismatch);
    if (!sink_->end()) return fail(Result::kWriteFailed);                  // only now is it bootable
    active_ = false;
    return Result::kNone;
}

void Installer::abort() {
    if (active_ && sink_) sink_->abort();
    active_ = false;
    if (failure_ == Result::kNone) failure_ = Result::kWriteFailed;
}

}  // namespace release
