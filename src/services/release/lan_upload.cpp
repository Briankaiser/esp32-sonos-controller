#include "lan_upload.h"

#include <string.h>

namespace release {

LanUpload::LanUpload(const Config& cfg) : cfg_(cfg) {
    memset(&manifest_, 0, sizeof(manifest_));
}

void LanUpload::refuse(Result r, const char* msg) {
    if (status_ == Status::kRefused) return;       // the first failure is the one reported
    if (writing_) {
        if (cfg_.unsigned_mode) cfg_.sink->abort(); else installer_.abort();
    }
    writing_ = false;
    status_ = Status::kRefused;
    result_ = r;
    message_ = msg;
}

void LanUpload::part_start(const char* field_name) {
    if (status_ == Status::kRefused) { part_ = Part::kIgnored; return; }

    // The running image is the only copy the bootloader can roll back to once the
    // inactive slot is overwritten, so nothing may be installed until it has
    // proven itself. (A reboot resolves it either way.)
    if (cfg_.image_pending) {
        refuse(Result::kDeferredBusy, "the running firmware is not confirmed yet; try again in a minute");
        part_ = Part::kIgnored;
        return;
    }

    if (cfg_.unsigned_mode) {
        // Any file part is the image; only the first one counts.
        if (image_seen_) { part_ = Part::kIgnored; return; }
        image_seen_ = true;
        part_ = Part::kImage;
        if (!cfg_.sink->begin(0)) { refuse(Result::kWriteFailed, "could not start the update (is another update running?)"); return; }
        writing_ = true;
        return;
    }

    if (field_name && strcmp(field_name, "manifest") == 0) {
        if (have_manifest_ || mlen_ != 0) { refuse(Result::kManifestInvalid, "more than one manifest"); return; }
        part_ = Part::kManifest;
        return;
    }
    if (field_name && strcmp(field_name, "image") == 0) {
        if (!have_manifest_) {
            refuse(Result::kManifestInvalid, "a signed manifest is required before the image");
            part_ = Part::kIgnored;
            return;
        }
        if (image_seen_) { refuse(Result::kManifestInvalid, "more than one image"); return; }
        image_seen_ = true;
        part_ = Part::kImage;
        const Result r = installer_.begin(manifest_, cfg_.sink);
        if (r != Result::kNone) {
            refuse(r, r == Result::kManifestInvalid ? "image does not fit the update slot"
                                                    : "could not start the update (is another update running?)");
            return;
        }
        writing_ = true;
        return;
    }
    part_ = Part::kIgnored;
}

void LanUpload::part_data(const uint8_t* data, size_t len) {
    if (status_ == Status::kRefused || len == 0) return;
    switch (part_) {
        case Part::kManifest:
            if (mlen_ + len > sizeof(mbuf_)) { moverflow_ = true; return; }
            memcpy(mbuf_ + mlen_, data, len);
            mlen_ += len;
            break;
        case Part::kImage:
            if (cfg_.unsigned_mode) {
                if (!cfg_.sink->write(data, len)) refuse(Result::kWriteFailed, "flash write failed");
            } else {
                const Result r = installer_.feed(data, len);
                if (r == Result::kDigestMismatch) refuse(r, "image is longer than its manifest says");
                else if (r != Result::kNone)      refuse(r, "flash write failed");
            }
            break;
        default:
            break;
    }
}

void LanUpload::part_end() {
    if (status_ == Status::kRefused) { part_ = Part::kNone; return; }
    const Part ended = part_;
    part_ = Part::kNone;

    if (ended == Part::kManifest) {
        if (moverflow_) { refuse(Result::kManifestInvalid, "manifest is too large"); return; }
        Manifest m;
        const Result r = parse_signed(mbuf_, mlen_, cfg_.verify, cfg_.verify_ctx, &m);
        if (r == Result::kSignatureInvalid) { refuse(r, "manifest signature is not valid"); return; }
        if (r != Result::kNone)             { refuse(r, "manifest is not valid"); return; }

        const Candidate cand{m.version, m.board};
        const Decision d = decide(Transport::kLan, cfg_.running_version, cfg_.running_board,
                                  Channel::kProduction, cand, RollbackMemory());
        switch (d) {
            case Decision::kInstall:        break;
            case Decision::kUpToDate:       refuse(Result::kUpToDate, "that version is already running"); return;
            case Decision::kDowngrade:      refuse(Result::kDowngradeRefused, "older than the running version"); return;
            case Decision::kBoardMismatch:  refuse(Result::kBoardMismatch, "firmware is for a different board"); return;
            default:                        refuse(decision_result(d), "update refused"); return;
        }
        manifest_ = m;
        have_manifest_ = true;
        return;
    }

    if (ended == Part::kImage) {
        if (cfg_.unsigned_mode) {
            if (!cfg_.sink->end()) { refuse(Result::kWriteFailed, "could not finalize the update"); return; }
            writing_ = false;
            return;
        }
        const Result r = installer_.finish();
        if (r == Result::kDigestMismatch) { refuse(r, "image does not match its manifest"); return; }
        if (r != Result::kNone)           { refuse(r, "could not finalize the update"); return; }
        writing_ = false;
    }
}

void LanUpload::abort() {
    if (status_ == Status::kRefused) return;
    if (writing_) {
        if (cfg_.unsigned_mode) cfg_.sink->abort(); else installer_.abort();
        writing_ = false;
    }
    status_ = Status::kRefused;
    result_ = Result::kWriteFailed;
    message_ = "upload was interrupted";
}

LanUpload::Status LanUpload::finish() {
    if (status_ == Status::kRefused) return status_;
    const bool image_done = image_seen_ && !writing_;
    if (!image_done) {
        refuse(Result::kManifestInvalid, cfg_.unsigned_mode ? "no firmware image was sent"
                                                            : "a signed manifest and image are required");
        return status_;
    }
    status_ = Status::kComplete;
    return status_;
}

}  // namespace release
