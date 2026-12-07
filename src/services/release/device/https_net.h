#pragma once

#include "../updater.h"

namespace release {

// Net implementation over TLS with full certificate validation (the IDF CA
// bundle compiled into the Arduino core). Follows at most kMaxRedirects hops,
// each HTTPS and on an allow-listed host, one connection at a time under the
// shared TLS gate (which also waits for internal-RAM headroom).
class HttpsNet : public Net {
public:
    Status get(const char* url, size_t max_bytes, BodySink sink, void* ctx) override;
};

// Allow-list used for the manifest's image URL and every redirect hop.
bool url_allowed(const char* url);

}  // namespace release
