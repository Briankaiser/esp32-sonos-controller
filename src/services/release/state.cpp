#include "state.h"

#include <mutex>
#include <stdio.h>
#include <string.h>

namespace release {

const char* install_source_str(InstallSource s) {
    switch (s) {
        case InstallSource::kOnline:      return "online";
        case InstallSource::kLan:         return "lan";
        case InstallSource::kLanUnsigned: return "lan_unsigned";
        case InstallSource::kUnknown:     break;
    }
    return "unknown";
}

size_t write_status_json(const Snapshot& s, uint32_t now_ms, char* buf, size_t cap) {
    char age[16];
    if (s.checked) {
        snprintf(age, sizeof(age), "%lu", static_cast<unsigned long>((now_ms - s.last_check_ms) / 1000u));
    } else {
        snprintf(age, sizeof(age), "null");
    }
    // latest_version is only ever set from a validated release version, so it
    // contains no characters that need JSON escaping.
    return static_cast<size_t>(snprintf(
        buf, cap,
        "  \"online_update\": {\n"
        "    \"enabled\": %s,\n"
        "    \"channel\": \"%s\",\n"
        "    \"last_result\": \"%s\",\n"
        "    \"last_check_age_s\": %s,\n"
        "    \"latest_version\": \"%s\",\n"
        "    \"pending_verify\": %s,\n"
        "    \"install_source\": \"%s\"\n"
        "  },\n",
        s.enabled ? "true" : "false", channel_str(s.channel), result_str(s.last_result),
        age, s.latest_version, s.pending_verify ? "true" : "false",
        install_source_str(s.install_source)));
}

namespace state {

namespace {
std::mutex g_mu;
Snapshot   g_s;
}  // namespace

namespace {
// Versions are compared ignoring one leading 'v' (git tags carry it, manifests don't).
bool same_version(const char* a, const char* b) {
    if (*a == 'v') ++a;
    if (*b == 'v') ++b;
    return strcmp(a, b) == 0;
}
}  // namespace

void init(bool enabled, Channel channel, InstallSource stored_source,
          const char* stored_source_version, const char* running_version) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_s = Snapshot();
    g_s.enabled = enabled;
    g_s.channel = channel;
    const bool same_image = stored_source_version && running_version &&
                            same_version(stored_source_version, running_version);
    g_s.install_source = same_image ? stored_source : InstallSource::kUnknown;
}

void set_enabled(bool on)               { std::lock_guard<std::mutex> l(g_mu); g_s.enabled = on; }
void set_channel(Channel c)             { std::lock_guard<std::mutex> l(g_mu); g_s.channel = c; }
void set_result(Result r)               { std::lock_guard<std::mutex> l(g_mu); g_s.last_result = r; }
void set_pending_verify(bool pending)   { std::lock_guard<std::mutex> l(g_mu); g_s.pending_verify = pending; }
void set_install_source(InstallSource s){ std::lock_guard<std::mutex> l(g_mu); g_s.install_source = s; }

void record_check(Result r, uint32_t now_ms) {
    std::lock_guard<std::mutex> l(g_mu);
    g_s.last_result = r;
    g_s.checked = true;
    g_s.last_check_ms = now_ms;
}

void set_latest_version(const char* v) {
    std::lock_guard<std::mutex> l(g_mu);
    strncpy(g_s.latest_version, v ? v : "", sizeof(g_s.latest_version) - 1);
    g_s.latest_version[sizeof(g_s.latest_version) - 1] = '\0';
}

Snapshot snapshot() {
    std::lock_guard<std::mutex> l(g_mu);
    return g_s;
}

}  // namespace state
}  // namespace release
