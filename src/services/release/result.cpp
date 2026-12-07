#include "result.h"

namespace release {

const char* result_str(Result r) {
    switch (r) {
        case Result::kNone:              return "none";
        case Result::kUpToDate:          return "up_to_date";
        case Result::kInstalled:         return "installed";
        case Result::kDowngradeRefused:  return "downgrade_refused";
        case Result::kChannelMismatch:   return "channel_mismatch";
        case Result::kBoardMismatch:     return "board_mismatch";
        case Result::kDevBuild:          return "dev_build";
        case Result::kClockUnset:        return "clock_unset";
        case Result::kUnreachable:       return "unreachable";
        case Result::kNotFound:          return "not_found";
        case Result::kTlsFailed:         return "tls_failed";
        case Result::kRedirectRefused:   return "redirect_refused";
        case Result::kManifestInvalid:   return "manifest_invalid";
        case Result::kSignatureInvalid:  return "signature_invalid";
        case Result::kDigestMismatch:    return "digest_mismatch";
        case Result::kWriteFailed:       return "write_failed";
        case Result::kMemoryWaitGaveUp:  return "memory_wait_gave_up";
        case Result::kDeferredBusy:      return "deferred_busy";
        case Result::kRolledBack:        return "rolled_back";
    }
    return "none";
}

}  // namespace release
