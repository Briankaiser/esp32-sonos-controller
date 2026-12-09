#include "updater.h"

#include <stdio.h>
#include <string.h>
#include <memory>
#include <new>

namespace release {

#ifndef OPENSONOS_RELEASE_BASE_URL
#define OPENSONOS_RELEASE_BASE_URL "https://github.com/Briankaiser/esp32-sonos-controller/releases/download"
#endif

bool default_manifest_url(char* buf, size_t cap, Channel channel, const char* board) {
    if (!board || !*board) return false;
    const int n = snprintf(buf, cap, "%s/channel-%s/manifest-%s.signed", OPENSONOS_RELEASE_BASE_URL,
                           channel_str(channel), board);
    return n > 0 && static_cast<size_t>(n) < cap;
}

Result net_status_result(Net::Status s) {
    switch (s) {
        case Net::Status::kOk:                return Result::kNone;
        case Net::Status::kNotFound:          return Result::kNotFound;
        case Net::Status::kUnreachable:       return Result::kUnreachable;
        case Net::Status::kTlsFailed:         return Result::kTlsFailed;
        case Net::Status::kRedirectRefused:   return Result::kRedirectRefused;
        case Net::Status::kMemoryWaitGaveUp:  return Result::kMemoryWaitGaveUp;
        case Net::Status::kTooLarge:          return Result::kManifestInvalid;
        case Net::Status::kAborted:           return Result::kUnreachable;
    }
    return Result::kUnreachable;
}

namespace {

struct ManifestBuf {
    uint8_t data[kMaxManifestBytes];
    size_t  len = 0;
};

bool collect_manifest(void* ctx, const uint8_t* p, size_t n) {
    ManifestBuf* b = static_cast<ManifestBuf*>(ctx);
    if (b->len + n > sizeof(b->data)) return false;
    memcpy(b->data + b->len, p, n);
    b->len += n;
    return true;
}

struct ImageCtx {
    Installer* inst;
    bool (*enabled)();
    Result failure = Result::kNone;
    bool   cancelled = false;
};

bool feed_image(void* ctx, const uint8_t* p, size_t n) {
    ImageCtx* c = static_cast<ImageCtx*>(ctx);
    if (!c->enabled()) {                       // turned off mid-download
        c->cancelled = true;
        c->inst->abort();
        return false;
    }
    const Result r = c->inst->feed(p, n);
    if (r != Result::kNone) { c->failure = r; return false; }
    return true;
}

}  // namespace

UpdateOutcome run_update_check(const UpdaterEnv& env) {
    UpdateOutcome out;

    if (!env.clock_set()) { out.result = Result::kClockUnset; return out; }

    char url[200];
    if (!env.manifest_url(url, sizeof(url), env.channel, env.running_board)) {
        out.result = Result::kManifestInvalid;
        return out;
    }

    // 1. Fetch the signed manifest.
    // The 4 KB document buffer lives on the heap, not this task's stack: the TLS
    // call chain below it is deep and the stack is shared with the art worker.
    std::unique_ptr<ManifestBuf> mb(new (std::nothrow) ManifestBuf());
    if (!mb) { out.result = Result::kMemoryWaitGaveUp; return out; }
    Net::Status ns = env.net->get(url, kMaxManifestBytes, collect_manifest, mb.get());
    if (ns != Net::Status::kOk) { out.result = net_status_result(ns); return out; }

    // 2. Verify the signature, then parse.
    Manifest m;
    Result r = parse_signed(mb->data, mb->len, env.verify, env.verify_ctx, &m);
    mb.reset();                                   // not needed while the image downloads
    if (r != Result::kNone) { out.result = r; return out; }
    out.manifest_ok = true;
    strncpy(out.latest_version, m.version, sizeof(out.latest_version) - 1);

    // 3. Policy: board, channel, ordering, dev build, rolled-back versions.
    const Candidate cand{m.version, m.board};
    const Decision d = decide(Transport::kOnline, env.running_version, env.running_board,
                              env.channel, cand, env.rollbacks);
    if (d != Decision::kInstall) { out.result = decision_result(d); return out; }

    if (!env.url_allowed(m.url)) { out.result = Result::kRedirectRefused; return out; }

    // The running image is the rollback target until confirmed: never overwrite it.
    if (env.pending && env.pending()) { out.result = Result::kDeferredBusy; return out; }

    // 4. Only install when the user is not interacting and nothing else is fetching.
    if (!env.idle()) { out.result = Result::kDeferredBusy; return out; }

    // 5. Stream the image into the inactive slot, verified against the manifest.
    Installer inst;
    r = inst.begin(m, env.sink);
    if (r != Result::kNone) { out.result = r; return out; }

    ImageCtx ic{&inst, env.enabled};
    ns = env.net->get(m.url, m.size, feed_image, &ic);
    if (ic.cancelled) { out.result = Result::kNone; return out; }
    if (ic.failure != Result::kNone) { out.result = ic.failure; return out; }
    if (ns != Net::Status::kOk) {
        inst.abort();
        out.result = ns == Net::Status::kTooLarge ? Result::kDigestMismatch : net_status_result(ns);
        return out;
    }

    // 6. Size and digest are checked here; only then does the image become bootable.
    r = inst.finish();
    if (r != Result::kNone) { out.result = r; return out; }

    out.result = Result::kInstalled;
    out.reboot = true;
    return out;
}

}  // namespace release
