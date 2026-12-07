#pragma once

// Closed vocabulary for the last online-update outcome. The strings are the
// values reported on /status (`online_update.last_result`).
namespace release {

enum class Result : unsigned char {
    kNone = 0,
    kUpToDate,
    kInstalled,
    kDowngradeRefused,
    kChannelMismatch,
    kBoardMismatch,
    kDevBuild,
    kClockUnset,
    kUnreachable,
    kNotFound,
    kTlsFailed,
    kRedirectRefused,
    kManifestInvalid,
    kSignatureInvalid,
    kDigestMismatch,
    kWriteFailed,
    kMemoryWaitGaveUp,
    kDeferredBusy,
    kRolledBack,
};

const char* result_str(Result r);

}  // namespace release
