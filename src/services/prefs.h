#pragma once
#include <Arduino.h>

namespace prefs {

constexpr uint32_t kResetCountdownStartMs =  5000;
constexpr uint32_t kResetTotalMs          = 15000;
constexpr uint32_t kMuteShortPressMs      =  1000;

bool   is_provisioned();

String wifi_ssid();
String wifi_pass();
String home_room();
void   set_home_room(const String& uuid);
bool   group_volume_mode();                   // false = home room only (default); true = whole group
void   set_group_volume_mode(bool whole_group);
bool   lyrics_enabled();                       // true = fetch & show synced lyrics (default)
void   set_lyrics_enabled(bool on);
String ota_pass();

// Online (internet) firmware updates. Off by default; the channel is 0 =
// production (default), 1 = prerelease. install_source records how the running
// image was installed (0 unknown, 1 online, 2 LAN signed, 3 LAN unsigned) and
// install_source_version the firmware version it was recorded for, so a later
// USB flash is not mistaken for it.
bool    online_update_enabled();
void    set_online_update_enabled(bool on);
uint8_t update_channel();
void    set_update_channel(uint8_t channel);
uint8_t install_source();
String  install_source_version();
void    set_install_source(uint8_t source, const String& version);

// Rolled-back-version memory for online updates: the version the bootloader
// last rolled back and how many times. Cleared by a LAN install or a confirmed boot.
String  rollback_version();
uint8_t rollback_count();
void    set_rollback_memory(const String& version, uint8_t count);
void    clear_rollback_memory();

// All-or-nothing write of all provisioning fields.
void store_provisioning(const String& ssid, const String& pass,
                        const String& ota);

// Clears the opensonos NVS namespace and reboots to portal mode.
// Short-press mute is derivable from an EncoderButtonDown/Up pair;
// this reset path is the only consumer of the 30-second hold logic.
void factory_reset();

} // namespace prefs
