## Context

Arduino's WiFi core defaults to minimum modem power save on this chip and the
firmware never changes it. The WiFi driver's buffer counts are compile-time
constants in the prebuilt libraries, so burst size cannot be capped at runtime;
what can be changed is how bursty the arrival is.

## Decisions

- Call `WiFi.setSleep(false)` before `WiFi.begin()`. Arduino stores the mode and
  applies it each time the station starts, so it also holds across reconnects
  and the roam monitor's re-join.
- Report `wifi_power_save` on `/status` as a string (`none`, `min_modem`,
  `max_modem`) read from `WiFi.getSleep()`; held state only.
- Treat this as an experiment judged by the heap-dip counters: if dips do not
  improve it can be reverted without loss, since power use is irrelevant for a
  mains-powered controller.

## Risks

- Slightly higher power draw and a little more heat; acceptable on mains power.
- Some access points behave differently with a non-sleeping client; none is
  expected, and the nightly logger would show RSSI/reselect changes.
