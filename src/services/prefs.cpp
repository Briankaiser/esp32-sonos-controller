#include "prefs.h"
#include <Preferences.h>
#include "display_recovery.h"

namespace {
    constexpr const char* kNs    = "opensonos";
    constexpr const char* kSsid  = "wifi_ssid";
    constexpr const char* kPass  = "wifi_pass";
    constexpr const char* kRoom  = "home_room";
    constexpr const char* kGvol  = "grp_vol";
    constexpr const char* kLyrics = "lyrics_on";
    constexpr const char* kOta   = "ota_pass";
    constexpr const char* kOuOn  = "ou_on";
    constexpr const char* kOuChan = "ou_chan";
    constexpr const char* kInstSrc = "inst_src";
    constexpr const char* kInstVer = "inst_ver";
    constexpr const char* kRbVer = "rb_ver";
    constexpr const char* kRbCnt = "rb_cnt";
}

bool prefs::is_provisioned() {
    Preferences p;
    p.begin(kNs, true);
    String ssid = p.getString(kSsid, "");
    String pass = p.getString(kPass, "");
    p.end();
    return !ssid.isEmpty() && !pass.isEmpty();
}

String prefs::wifi_ssid() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.getString(kSsid, "");
    p.end();
    return v;
}

String prefs::wifi_pass() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.getString(kPass, "");
    p.end();
    return v;
}

String prefs::home_room() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.getString(kRoom, "");
    p.end();
    return v;
}

void prefs::set_home_room(const String& uuid) {
    Preferences p;
    p.begin(kNs, false);
    p.putString(kRoom, uuid);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
    Serial.printf("[Prefs] home_room set to %s\n", uuid.c_str());
}

bool prefs::group_volume_mode() {
    Preferences p;
    p.begin(kNs, true);
    bool v = p.getBool(kGvol, false);
    p.end();
    return v;
}

void prefs::set_group_volume_mode(bool whole_group) {
    Preferences p;
    p.begin(kNs, false);
    p.putBool(kGvol, whole_group);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
    Serial.printf("[Prefs] group_volume_mode set to %s\n", whole_group ? "whole_group" : "home_room_only");
}

bool prefs::lyrics_enabled() {
    Preferences p;
    p.begin(kNs, true);
    bool v = p.getBool(kLyrics, true);   // default on
    p.end();
    return v;
}

void prefs::set_lyrics_enabled(bool on) {
    Preferences p;
    p.begin(kNs, false);
    p.putBool(kLyrics, on);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
    Serial.printf("[Prefs] lyrics_enabled set to %s\n", on ? "on" : "off");
}

String prefs::ota_pass() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.getString(kOta, "");
    p.end();
    return v;
}

bool prefs::online_update_enabled() {
    Preferences p;
    p.begin(kNs, true);
    bool v = p.getBool(kOuOn, false);   // default off
    p.end();
    return v;
}

void prefs::set_online_update_enabled(bool on) {
    Preferences p;
    p.begin(kNs, false);
    p.putBool(kOuOn, on);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
    Serial.printf("[Prefs] online_update_enabled set to %s\n", on ? "on" : "off");
}

uint8_t prefs::update_channel() {
    Preferences p;
    p.begin(kNs, true);
    uint8_t v = p.getUChar(kOuChan, 0);   // default production
    p.end();
    return v == 1 ? 1 : 0;
}

void prefs::set_update_channel(uint8_t channel) {
    Preferences p;
    p.begin(kNs, false);
    p.putUChar(kOuChan, channel == 1 ? 1 : 0);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
    Serial.printf("[Prefs] update_channel set to %s\n", channel == 1 ? "prerelease" : "production");
}

uint8_t prefs::install_source() {
    Preferences p;
    p.begin(kNs, true);
    uint8_t v = p.getUChar(kInstSrc, 0);
    p.end();
    return v <= 3 ? v : 0;
}

String prefs::install_source_version() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.getString(kInstVer, "");
    p.end();
    return v;
}

void prefs::set_install_source(uint8_t source, const String& version) {
    Preferences p;
    p.begin(kNs, false);
    p.putUChar(kInstSrc, source <= 3 ? source : 0);
    p.putString(kInstVer, version);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
}

String prefs::rollback_version() {
    Preferences p;
    p.begin(kNs, true);
    String v = p.isKey(kRbVer) ? p.getString(kRbVer, "") : String();   // avoid a NOT_FOUND error log
    p.end();
    return v;
}

uint8_t prefs::rollback_count() {
    Preferences p;
    p.begin(kNs, true);
    uint8_t v = p.getUChar(kRbCnt, 0);
    p.end();
    return v;
}

void prefs::set_rollback_memory(const String& version, uint8_t count) {
    Preferences p;
    p.begin(kNs, false);
    p.putString(kRbVer, version);
    p.putUChar(kRbCnt, count);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
}

void prefs::clear_rollback_memory() {
    Preferences p;
    p.begin(kNs, false);
    p.remove(kRbVer);
    p.remove(kRbCnt);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
}

void prefs::store_provisioning(const String& ssid, const String& pass,
                               const String& ota) {
    Preferences p;
    p.begin(kNs, false);
    p.putString(kSsid, ssid);
    p.putString(kPass, pass);
    p.putString(kOta,  ota);
    p.end();
    display_recovery::request(display_recovery::Reason::kSettings);   // a flash write; see bsp::rebuild_display
}

void prefs::factory_reset() {
    Preferences p;
    p.begin(kNs, false);
    p.clear();
    p.end();
    ESP.restart();
}
