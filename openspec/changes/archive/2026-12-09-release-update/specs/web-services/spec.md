## MODIFIED Requirements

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

## ADDED Requirements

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
