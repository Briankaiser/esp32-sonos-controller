## ADDED Requirements

### Requirement: WiFi Radio Stays Awake

The device SHALL keep its WiFi radio fully awake, with modem power save disabled, from the time it joins its home network and for as long as it runs, including after any reconnect or re-join.

#### Scenario: Power save is off after boot

- **WHEN** the device has joined its home network after boot
- **THEN** WiFi modem power save is disabled

#### Scenario: Power save stays off after a reconnect

- **WHEN** the device reconnects or re-joins its network after a disconnect or a roam
- **THEN** WiFi modem power save is still disabled

### Requirement: Status Endpoint Reports WiFi Power Save Mode

`GET /status` SHALL report the active WiFi power-save mode as `none`, `min_modem` or `max_modem`. The value SHALL be read from already-held state with no new device queries.

#### Scenario: Power save reported as none

- **WHEN** a client requests `/status` on a running device
- **THEN** the response reports the WiFi power-save mode as `none`
