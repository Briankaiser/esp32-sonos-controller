## ADDED Requirements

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
