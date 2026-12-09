## Purpose

Exposes an HTTP server on the device's home WiFi network for: capturing the current display as a BMP image for visual review, uploading new firmware over the air without a USB connection, and managing home room configuration remotely.
## Requirements
### Requirement: Device Connects to Home WiFi on Boot

After confirming provisioned credentials are present, the device SHALL connect to the home WiFi network using the SSID and password stored in NVS. The device SHALL log its assigned IP address to serial once the connection is established, so the operator can locate the HTTP endpoints without a network scan.

#### Scenario: Successful WiFi connection logs IP

- **WHEN** the device boots with valid WiFi credentials in NVS
- **THEN** the device connects to the home WiFi network in station mode
- **AND** the device prints its assigned IP address to the serial console

#### Scenario: WiFi connection failure is reported

- **WHEN** the device attempts to connect to the home network and does not receive an IP within 15 seconds
- **THEN** the device prints a connection-failed message to the serial console
- **AND** the device continues booting without the HTTP server

### Requirement: Screenshot Endpoint Returns Current Display as BMP

The device SHALL expose `GET /screenshot` on port 80. A successful response SHALL contain the full contents of the active LVGL display rendered as a valid 24-bit BMP image. The endpoint SHALL require no authentication.

#### Scenario: Screenshot returns BMP with correct content type

- **WHEN** a client on the home network issues `GET /screenshot`
- **THEN** the device responds with HTTP 200
- **AND** the `Content-Type` header is `image/bmp`
- **AND** the response body is a valid BMP file representing the current display contents

#### Scenario: Concurrent screenshot request is serialized

- **WHEN** a second `GET /screenshot` request arrives while a screenshot is already being captured
- **THEN** the second request waits for the first to complete before the capture begins
- **AND** both requests eventually receive a valid BMP response

### Requirement: OTA Update Endpoint Accepts Authenticated Firmware Upload

The device SHALL expose `POST /update` on port 80. The endpoint SHALL require the correct OTA password, supplied in the `X-OTA-Password` request header, before accepting anything. On an incorrect password the device SHALL respond with HTTP 401 and reject the upload without writing any data.

By default the upload SHALL consist of a signed manifest followed by the firmware image, and the device SHALL apply to it the same checks it applies to an online update: the manifest signature is verified before any image byte is written, the manifest's board must equal the running board, the image must match the signed size and SHA-256 before it is made bootable, and a version equal to or lower than a running release version is refused. The update channel setting, the Online Updates setting and the development-build restriction do not apply to a LAN upload, because the operator chose the release explicitly. An upload with a missing or invalid manifest SHALL be refused without writing any data.

The device SHALL accept an image with no manifest only when the request explicitly asks for unsigned-upload mode. In that mode the password is still required and signature, version and digest checks are skipped; this is the path for development builds, downgrades and recovery.

In both modes, on success the device SHALL apply the firmware, respond with HTTP 200 and reboot, and the new image SHALL be subject to the same healthy-or-roll-back rule as an online update. On refusal the response SHALL state the reason.

#### Scenario: Authenticated upload applies firmware and reboots

- **WHEN** a client sends `POST /update` with the correct password, a validly signed manifest for this board with a newer version, and the matching image
- **THEN** the device writes the firmware
- **AND** the device responds with HTTP 200 and a confirmation message
- **AND** the device reboots into the new firmware

#### Scenario: Wrong password is rejected before any write

- **WHEN** a client sends a `POST /update` with an incorrect `X-OTA-Password` header
- **THEN** the device responds with HTTP 401
- **AND** no firmware data is written to flash

#### Scenario: Image without a manifest is refused by default

- **WHEN** a client sends the correct password and a firmware image with no manifest, without asking for unsigned-upload mode
- **THEN** the device responds with HTTP 400 stating that a signed manifest is required
- **AND** no firmware data is written to flash

#### Scenario: Bad signature is refused before any write

- **WHEN** a client sends the correct password and a manifest whose signature does not verify
- **THEN** the device responds with HTTP 400
- **AND** no firmware data is written to flash

#### Scenario: Image does not match its manifest

- **WHEN** the uploaded image's size or SHA-256 differs from the signed manifest
- **THEN** the device responds with HTTP 400
- **AND** the device remains on the current firmware

#### Scenario: Signed downgrade is refused

- **WHEN** the device runs release `1.3.0` and a signed upload names `1.2.0`
- **THEN** the device responds with HTTP 400 and remains on the current firmware

#### Scenario: Signed release onto a development build

- **WHEN** the device runs a development build and a signed upload for its board is sent
- **THEN** the upload is accepted

#### Scenario: Unsigned-upload mode

- **WHEN** a client sends the correct password, asks for unsigned-upload mode, and sends a valid firmware image
- **THEN** the device writes the firmware, responds with HTTP 200 and reboots

#### Scenario: Malformed upload is rejected with 400

- **WHEN** a client sends a `POST /update` with the correct password but a body that is not a valid firmware image
- **THEN** the device responds with HTTP 400
- **AND** the device remains on the current firmware

### Requirement: Device Exposes Discovered Speaker List via HTTP

The device SHALL expose `GET /rooms` on port 80. The response SHALL be a JSON array where each element represents one discovered Sonos speaker. Each element SHALL include at minimum the speaker's UUID and its human-readable friendly name. When no speakers have been discovered yet, the response SHALL be an empty JSON array. The endpoint SHALL require no authentication.

#### Scenario: Speakers have been discovered

- **WHEN** a client issues `GET /rooms` and one or more Sonos speakers have been discovered
- **THEN** the device responds with HTTP 200
- **AND** the `Content-Type` header is `application/json`
- **AND** the body is a JSON array with one object per speaker containing `"uuid"` and `"name"` fields

#### Scenario: No speakers discovered yet

- **WHEN** a client issues `GET /rooms` and no discovery cycle has completed or no speakers were found
- **THEN** the device responds with HTTP 200
- **AND** the body is an empty JSON array `[]`

### Requirement: Device Accepts Home Room Selection via HTTP

The device SHALL expose `POST /rooms/select` on port 80. The endpoint SHALL accept a `uuid` parameter in either a URL-encoded form body or as a query parameter. If the UUID is non-empty, the device SHALL write it to NVS as the home room UUID. The next discovery cycle SHALL attempt to resolve the stored UUID against the speaker inventory. The endpoint SHALL require no authentication. If the UUID is empty or the parameter is absent, the device SHALL respond with HTTP 400.

#### Scenario: Valid UUID is stored as home room

- **WHEN** a client sends `POST /rooms/select` with a non-empty `uuid` parameter
- **THEN** the device responds with HTTP 200
- **AND** the `Content-Type` header is `application/json`
- **AND** the response body confirms the stored UUID
- **AND** the next discovery cycle resolves the home room if the UUID matches a discovered speaker

#### Scenario: Missing or empty UUID returns 400

- **WHEN** a client sends `POST /rooms/select` with an empty or absent `uuid` parameter
- **THEN** the device responds with HTTP 400
- **AND** the NVS home room value is unchanged

### Requirement: Running Firmware Version Is Discoverable

The device SHALL be built with a firmware version string that identifies the
running build. On boot, after establishing the WiFi connection, the device SHALL
log this version string to the serial console. The version string SHALL also be
reported by the status endpoint (see below), so an operator or tool can tell
which firmware a device is running without a USB connection. When build-time
version metadata is unavailable, the device SHALL report a non-empty fallback
value rather than an empty string.

#### Scenario: Firmware version is logged on boot

- **WHEN** the device boots and connects to the home WiFi network
- **THEN** the device prints its firmware version string to the serial console

#### Scenario: Firmware version is never empty

- **WHEN** the firmware is built without usable version metadata
- **THEN** the reported firmware version is a non-empty fallback string
- **AND** it is never reported as an empty string or absent field

### Requirement: Status Endpoint Returns Cached Device Status

The device SHALL expose `GET /status` on port 80. The response SHALL be a JSON
object describing the device's current state, and the `Content-Type` header
SHALL be `application/json`. The endpoint SHALL require no authentication.

Every field in the response SHALL be served from state the device already holds
in memory or in NVS. Handling a `GET /status` request SHALL NOT trigger any SSDP
discovery, SOAP call, or other outbound network request; it is a read of cached
state only.

The JSON object SHALL include at least the following fields:

- `device`: the constant string `"opensonos-controller"`, a stable identity
  marker that lets a network scan distinguish this device from any other HTTP
  server on port 80.
- `firmware_version`: the running firmware version string (never empty).
- `board`: the running board identifier string (never empty), naming the
  hardware profile the image was built for. A tool comparing this against a
  firmware image's target board can tell whether that image is compatible with
  this device.
- `wifi_connected`: boolean, true when the device is associated with the home
  WiFi network.
- `ip`: the device's current IP address as a string, or an empty string when
  not connected.
- `wifi_ssid`: the SSID of the connected WiFi network, or an empty string when
  not connected.
- `speaker_count`: integer count of Sonos speakers currently in the device's
  discovered inventory.
- `home_room_name`: the friendly name of the resolved home room, or an empty
  string when the home room is not currently resolved.
- `home_room_uuid`: the configured home room UUID, or an empty string when none
  is configured.
- `state_source`: `"gena"` when Sonos state is currently driven by healthy GENA
  event subscriptions, otherwise `"polling"`.

The HTTP server is only running while the device is connected to the home WiFi
network, so in practice a caller that reaches `/status` always observes
`wifi_connected: true` with a populated `ip` and `wifi_ssid`. The empty-string
values specified for the disconnected case are defensive defaults, not an
externally reachable state of this endpoint.

#### Scenario: Status returns cached JSON

- **WHEN** a client on the home network issues `GET /status`
- **THEN** the device responds with HTTP 200
- **AND** the `Content-Type` header is `application/json`
- **AND** the body is a JSON object containing `device`, `firmware_version`,
  `board`, `wifi_connected`, `ip`, `wifi_ssid`, `speaker_count`,
  `home_room_name`, `home_room_uuid`, and `state_source`
- **AND** the `device` field equals `"opensonos-controller"`
- **AND** the `board` field is a non-empty string

#### Scenario: Status handler performs no network I/O

- **WHEN** a client issues `GET /status`
- **THEN** the device answers from cached state only
- **AND** the request does not trigger an SSDP search, a SOAP request, or any
  other outbound network call

#### Scenario: Status reflects the active state source

- **WHEN** a client issues `GET /status` while GENA event subscriptions are
  healthy
- **THEN** the `state_source` field is `"gena"`
- **WHEN** a client issues `GET /status` while GENA subscriptions are not
  established
- **THEN** the `state_source` field is `"polling"`

#### Scenario: Status reflects an unresolved home room

- **WHEN** a client issues `GET /status` and no home room is currently resolved
  against the discovered speaker inventory
- **THEN** the device responds with HTTP 200
- **AND** the `home_room_name` field is an empty string
- **AND** the `home_room_uuid` field reflects the configured UUID, or an empty
  string when none is configured

### Requirement: Running Board Identifier Is Discoverable

The device SHALL be built with a board identifier string that names the hardware
profile the image was built for (the build's board/target identity, e.g.
`crowpanel_21_round`). On boot, after establishing the WiFi connection, the
device SHALL log this board identifier to the serial console. The board
identifier SHALL also be reported by the status endpoint (see below), so an
operator or tool can tell which board an image is running on — and therefore
which image is compatible with a given device — without a USB connection. The
board identifier SHALL be a non-empty, stable string for a given build target
and SHALL be identical across firmware versions built for the same board.

#### Scenario: Board identifier is logged on boot

- **WHEN** the device boots and connects to the home WiFi network
- **THEN** the device prints its board identifier string to the serial console

#### Scenario: Board identifier is stable across versions

- **WHEN** two firmware versions are built for the same board target
- **THEN** both report the same board identifier
- **AND** the identifier distinguishes them from an image built for a different
  board target

### Requirement: Status Endpoint Reports Memory Health And Device Identity

The `GET /status` response SHALL additionally include, served from cached state only:

- `device_id`: a stable per-device identifier that survives reboots and firmware updates and is unique across devices.
- `uptime_s`: seconds since the device last started.
- `heap_internal_free`, `heap_internal_min_free`, `heap_internal_largest`: current free internal RAM, the lowest free internal RAM since startup, and the largest contiguous free internal block, in bytes.
- `psram_free`, `psram_largest`: current free external RAM and its largest contiguous free block, in bytes.
- `alloc_fail_count`: the number of failed heap allocations since startup, and `alloc_fail_last`: the size, memory capabilities, calling function and task of the most recent failure.
- `dip_count` and `heap_dips`: the number of times internal free RAM fell below a low threshold since startup, and a bounded history of recent dips, each with the time since startup, duration, lowest free value, largest free block, and the activities (for example album-art fetch, TLS, JPEG decode, lyrics, speaker command, discovery, event notification) in progress at the time.
- `tls_psram_allocs` and `tls_fallback_allocs`: the number of TLS allocations placed in external RAM and the number that fell back to internal RAM.

Collecting these figures SHALL NOT affect interface frame rate or playback control.

#### Scenario: Reading memory health

- **WHEN** a client requests `GET /status`
- **THEN** the response includes the heap, external RAM, allocation-failure, dip-history and TLS allocation fields
- **AND** no outbound network request is made to produce them

#### Scenario: Distinguishing devices

- **WHEN** two controllers on the same network are queried
- **THEN** their `device_id` values differ
- **AND** each device reports the same `device_id` after a reboot

#### Scenario: Near-exhaustion is recorded

- **WHEN** internal free RAM briefly falls below the low threshold while an album-art fetch is in progress
- **THEN** a later `/status` response shows a dip entry listing the album-art fetch among the activities
- **AND** `heap_internal_min_free` reflects the lowest value reached

### Requirement: Status Endpoint Reports WiFi Signal Strength

The `GET /status` response SHALL include `wifi_rssi`: the received signal
strength of the device's current WiFi connection, as an integer in dBm
(typically between -30 and -90, higher meaning stronger). The value SHALL come
from state the WiFi driver already holds; reading it SHALL NOT cause any
network traffic. When the device is not associated with a network the field
SHALL be `null`.

#### Scenario: Signal strength is reported

- **WHEN** a client issues `GET /status` while the device is connected to the home WiFi
- **THEN** the response includes `wifi_rssi` as a negative integer in dBm
- **AND** the request triggers no outbound network call

#### Scenario: Signal strength when not associated

- **WHEN** the device is not associated with a WiFi network
- **THEN** `wifi_rssi` is `null`, not zero

### Requirement: Device Joins The Strongest Node Of Its Network

When the device joins its home WiFi network, at boot and on every automatic
reconnect, it SHALL consider every access point advertising the configured
network name across all channels and SHALL join the one with the strongest
signal, not merely the first one found. Only access points of the configured
network name are candidates.

#### Scenario: Several nodes share the network name

- **WHEN** the device joins the home network and several nodes of that network are in range
- **THEN** it joins the node with the strongest signal

#### Scenario: A single node in range

- **WHEN** only one node of the network is in range
- **THEN** the device joins it as before

### Requirement: Device Moves To A Clearly Stronger Node When Idle

While connected, if the signal has stayed weak (at or below -75 dBm) for at
least 10 minutes AND the device is idle (no playback for the idle period) AND
there is enough free internal memory to scan safely, the device SHALL scan for
other nodes of the same network. If one is at least 8 dB stronger than the
current link, the device SHALL re-join the network through it. The device SHALL
NOT attempt such a move more than once every 30 minutes, whether or not the
previous attempt found a better node, and SHALL never move while playing. If a
move fails to reconnect, the device SHALL recover through its normal reconnect
behaviour. Speaker playback is unaffected by a move; the controller's own
connection may be interrupted for a few seconds.

#### Scenario: Weak link with a clearly better node nearby

- **WHEN** the link has been at or below -75 dBm for 10 minutes while the device is idle
- **AND** a scan finds a node of the same network at least 8 dB stronger
- **THEN** the device re-joins through that node
- **AND** `wifi_reselects` in `/status` increases by one

#### Scenario: No clearly better node

- **WHEN** the link is weak and idle but no node is at least 8 dB stronger
- **THEN** the device stays connected where it is
- **AND** it does not scan again for at least 30 minutes

#### Scenario: Playback in progress

- **WHEN** the link is weak but the device is not idle
- **THEN** the device does not scan or move

### Requirement: Status Endpoint Reports The Connected Node

The `GET /status` response SHALL additionally include, from cached state only:
`wifi_bssid` (the hardware address of the node the device is connected to, as a
string, or an empty string when not connected), `wifi_channel` (the channel as an
integer, or `null` when not connected), and `wifi_reselects` (the number of times
the device has moved to a stronger node since startup).

#### Scenario: Reading the connected node

- **WHEN** a client issues `GET /status` while the device is connected
- **THEN** the response includes the node address, channel and move count
- **AND** no outbound network call is made to produce them

### Requirement: Status Endpoint Reports Online Update State

`GET /status` SHALL report an `online_update` object containing `enabled` (boolean), `channel` (`"production"` or `"prerelease"`), `last_result` (the device's last online-update result string), `last_check_age_s` (seconds since the last check, or `null` if none since boot), `latest_version` (newest version seen, or an empty string) and `pending_verify` (boolean, true while a newly installed image has not yet been confirmed healthy). The object SHALL also contain `install_source`, naming how the running image was installed: `"online"`, `"lan"`, `"lan_unsigned"`, or `"unknown"` when the device has no record. These values SHALL be read from already-held state and SHALL NOT trigger any outbound request.

#### Scenario: Default device

- **WHEN** a device with default settings is queried
- **THEN** `online_update` reports `enabled: false`, `channel: "production"`, `last_result: "none"`, `last_check_age_s: null`, `latest_version: ""`, `pending_verify: false`

#### Scenario: Newly installed image

- **WHEN** the device is queried during the first minute after booting a newly installed image
- **THEN** `pending_verify` is true

#### Scenario: Install source is reported

- **WHEN** the running image was installed by a signed LAN upload
- **THEN** `install_source` is `"lan"`

#### Scenario: Status performs no network I/O

- **WHEN** a client issues `GET /status`
- **THEN** the online-update fields are served from memory without any outbound request

### Requirement: Status Endpoint Reports The Running Image Digest

`GET /status` SHALL include `image_sha256`: the SHA-256 digest, as 64 lowercase hexadecimal characters, of the firmware image currently running, as stored in flash. For an image installed from a signed release this SHALL equal the `sha256` in that release's manifest. The digest SHALL be computed once after boot without blocking the interface task or any network operation and then served from memory; until it is available, and if it cannot be computed, `image_sha256` SHALL be `null`. Serving it SHALL cause no network traffic.

#### Scenario: Digest of a signed release

- **WHEN** a controller runs an image installed from a signed release, over the LAN or online
- **THEN** `/status` reports an `image_sha256` equal to that release manifest's `sha256` for the controller's board

#### Scenario: Two controllers on one release

- **WHEN** two controllers of the same board run the same release, one installed over the LAN and one online
- **THEN** both report the same `image_sha256`

#### Scenario: Digest not yet available

- **WHEN** `/status` is requested before the digest has been computed after boot
- **THEN** `image_sha256` is `null` and the rest of the response is unaffected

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

### Requirement: Status Endpoint Reports Task Stack Headroom

`GET /status` SHALL report a `task_stacks` object with one entry per firmware task, keyed by task name, giving the task's stack size in bytes (`size`) and the smallest amount of free stack observed since boot in bytes (`min_free`). The values SHALL be read from the device's own memory with no network or speaker queries.

#### Scenario: Stack headroom is reported for each task

- **WHEN** a client requests `/status` on a running device
- **THEN** the response contains `task_stacks` with an entry for each firmware task
- **AND** each entry reports `size` and `min_free` in bytes, with `min_free` no larger than `size`

### Requirement: Status Endpoint Reports Secure Fetch Headroom Waits

`GET /status` SHALL report, since boot, how many secure fetches had to wait for internal-RAM headroom before starting and how many of those were given up. These counts SHALL be read from already-held state, with no new network or device queries.

#### Scenario: No fetch ever waited

- **WHEN** no secure fetch has waited for headroom since boot
- **THEN** `/status` reports a waited count of 0 and a gave-up count of 0

#### Scenario: A fetch waited and then started

- **WHEN** a secure fetch waited for headroom and then started
- **THEN** the waited count increases by 1 and the gave-up count does not change

#### Scenario: A fetch was given up

- **WHEN** a secure fetch is given up because headroom did not return in time
- **THEN** both the waited count and the gave-up count increase by 1

### Requirement: Status Endpoint Reports Fetch Memory Cost By Phase

The `GET /status` response SHALL include `fetch_mem`: for each kind of
network fetch (`art_tls`, `art_plain`, `lyrics`), the number of fetches
started since boot and, for each phase of a fetch (`connect`, `first_read`,
`done`), an object reporting the drop in free internal RAM in bytes measured
from the start of that fetch: `max` (largest drop), `avg` (mean drop over the
fetches that reached the phase) and `big` (how many of those drops were at least
16 KB). A phase that has never been reached SHALL report `null` for `max` and
`avg` and `0` for `big`. For fetches that use TLS (`art_tls`, `lyrics`),
`fetch_mem` SHALL also report `connect_psram_avg` and `connect_psram_max`: the
mean and largest number of external-RAM allocations made by the TLS stack during
the connect phase, or `null` before any connect. Recording SHALL read counters only and
SHALL NOT cause any network traffic, allocate memory on the fetch's critical
path, or change fetch behavior.

#### Scenario: A TLS art fetch is recorded

- **WHEN** an album-art fetch over HTTPS runs
- **THEN** `fetch_mem.art_tls.count` increases by one
- **AND** each phase reports `max`, `avg` and `big` that include this fetch

#### Scenario: A kind that has not run yet

- **WHEN** no lyrics fetch has run since boot
- **THEN** `fetch_mem.lyrics.count` is `0`, each phase has `max` and `avg` of `null` and `big` of `0`, and `connect_psram_avg` and `connect_psram_max` are `null`

#### Scenario: A fetch that fails before data arrives

- **WHEN** a fetch fails after connecting but before reading data
- **THEN** the `connect` phase is recorded
- **AND** the later phases are left unchanged

#### Scenario: TLS memory placement is visible

- **WHEN** TLS connects have run
- **THEN** `connect_psram_avg` shows how many allocations per connect went to external RAM, so a connect that still takes large internal RAM can be told apart from one that does not

