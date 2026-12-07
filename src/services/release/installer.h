#pragma once

#include <stdint.h>
#include <stddef.h>
#include "manifest.h"
#include "result.h"
#include "sha256.h"

// Streams a firmware image into the inactive application slot, enforcing what
// the verified manifest signed: the exact size and SHA-256. This is the one
// install path shared by online updates and signed LAN uploads.
namespace release {

// Where image bytes go. The device implementation wraps the Arduino `Update`
// class; tests supply an in-memory sink.
class FlashSink {
public:
    virtual ~FlashSink() {}
    virtual size_t slot_size() = 0;                           // bytes available in the inactive slot
    virtual bool   begin(size_t total_bytes) = 0;             // 0 = size unknown (unsigned LAN upload)
    virtual bool   write(const uint8_t* data, size_t len) = 0;
    virtual bool   end() = 0;                                 // make the image bootable
    virtual void   abort() = 0;                               // discard; boot partition unchanged
};

class Installer {
public:
    // Starts an install of the manifest's image. Returns kNone, kManifestInvalid
    // (the image cannot fit the slot) or kWriteFailed (the sink refused to begin).
    Result begin(const Manifest& m, FlashSink* sink);

    // Writes the next chunk. Stops and discards on the first failure; later calls
    // return that same failure without writing. kDigestMismatch means more bytes
    // arrived than the manifest signed; kWriteFailed means the sink failed.
    Result feed(const uint8_t* data, size_t len);

    // Checks the byte count and SHA-256 against the signed values and only then
    // asks the sink to make the image bootable. kDigestMismatch / kWriteFailed on
    // failure, with the image discarded.
    Result finish();

    // Discards a partial install (connection lost, setting turned off).
    void abort();

    bool active() const { return active_; }
    size_t received() const { return received_; }

private:
    Result fail(Result r);

    FlashSink* sink_ = nullptr;
    Manifest   m_;
    Sha256     sha_;
    size_t     received_ = 0;
    bool       active_   = false;
    Result     failure_  = Result::kNone;
};

}  // namespace release
