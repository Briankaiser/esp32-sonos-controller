# release-update Specification

## Purpose
TBD - created by archiving change release-update. Update Purpose after archive.
## Requirements
### Requirement: Online Updates Are Opt-In Per Device

The device SHALL provide an Online Updates setting, persisted in NVS, that is **off by default**. While it is off, the device SHALL make no connection to the release host or to a time server on behalf of this capability, SHALL NOT download any image, and SHALL behave exactly as it would without this capability. The LAN OTA endpoint SHALL remain available regardless of this setting. The setting SHALL be per device; no fleet-wide control exists.

Turning the setting off while an image is downloading SHALL abort the download and discard it, leaving the running image and boot partition unchanged. Once a verified image has been made bootable, the pending reboot SHALL complete.

#### Scenario: Fresh device is off

- **WHEN** a device has never had the setting changed (including after a factory-fresh flash or an upgrade from firmware without this capability)
- **THEN** Online Updates is off
- **AND** the device makes no outbound connection to the release host

#### Scenario: Turning it off stops activity

- **WHEN** the user turns Online Updates off while no update is installing
- **THEN** no further checks are scheduled until it is turned on again

#### Scenario: Turning it off during a download

- **WHEN** the user turns Online Updates off while an image is downloading
- **THEN** the download is aborted and discarded
- **AND** the running image and boot partition are unchanged

#### Scenario: LAN OTA is unaffected

- **WHEN** Online Updates is off or on
- **THEN** `POST /update` on the LAN endpoint accepts authenticated firmware exactly as before

### Requirement: Update Channel Is Selectable

The device SHALL support two update channels, `production` and `prerelease`, selectable per device and persisted in NVS. The default SHALL be `production`. Each channel has its own manifest location. On the `production` channel the device SHALL refuse any manifest whose version carries a prerelease suffix, wherever that manifest was served from, so a release-candidate manifest placed on the production location is never installed. The `prerelease` channel SHALL accept both prerelease and production versions; the publishing process keeps its manifest at the newest of the two, so a device on `prerelease` is never stranded behind a production release.

#### Scenario: Default channel

- **WHEN** the channel has never been set
- **THEN** the channel is `production`

#### Scenario: Prerelease channel sees a release candidate

- **WHEN** the channel is `prerelease` and its manifest names `1.3.0-rc.1`, which is newer than the running version
- **THEN** the device treats `1.3.0-rc.1` as an update candidate

#### Scenario: Production channel refuses a release candidate

- **WHEN** the channel is `production` and the fetched manifest names `1.3.0-rc.1` with a valid signature
- **THEN** the manifest is refused and nothing is downloaded
- **AND** the last result is `channel_mismatch`

#### Scenario: Prerelease device is carried to the production release

- **WHEN** the channel is `prerelease`, the running version is `1.3.0-rc.1`, and production `1.3.0` is published
- **THEN** the device treats `1.3.0` as an update candidate

### Requirement: Version Ordering And Downgrade Protection

Versions SHALL be compared by Semantic Versioning precedence after removing a single leading `v`, with prerelease versions (`1.3.0-rc.2`) ordering below their release (`1.3.0`) and above earlier versions. The device SHALL install an image only when its version is strictly greater than the running version; it SHALL NOT install an equal or lower version for any reason, including a manifest that was valid when it was signed. When the running version is not exactly `MAJOR.MINOR.PATCH` or `MAJOR.MINOR.PATCH-rc.N` — a development build (commit-distance or `-dirty` suffix), a bare commit hash, or an unknown version — the device SHALL NOT self-update, so a bench or development image is never replaced by a release.

#### Scenario: Newer version is accepted

- **WHEN** the running version is `v1.2.0` and the manifest names `1.2.1`
- **THEN** the manifest is eligible for installation

#### Scenario: Same version is refused

- **WHEN** the manifest names the running version
- **THEN** nothing is downloaded and the last result is `up_to_date`

#### Scenario: Lower version is refused

- **WHEN** the running version is `1.3.0` and the manifest names `1.2.9`
- **THEN** nothing is downloaded
- **AND** the last result is `downgrade_refused`

#### Scenario: Release candidate is below its release

- **WHEN** the running version is `1.3.0` and the manifest names `1.3.0-rc.2`
- **THEN** it is refused as a downgrade

#### Scenario: Switching to production does not downgrade

- **WHEN** the device runs `1.3.0-rc.1` and the user switches the channel from `prerelease` to `production` while production is `1.2.0`
- **THEN** nothing is installed until a production version above `1.3.0-rc.1` exists

#### Scenario: Development build never self-updates

- **WHEN** the running version is `v1.2.0-5-g1a2b3c4`, ends in `-dirty`, is a bare commit hash, or is `unknown`
- **THEN** no update is installed regardless of the manifest
- **AND** the last result is `dev_build`

### Requirement: Updates Are Board-Specific

The device SHALL fetch the manifest for its own board identifier and SHALL install an image only when the manifest's board equals the running board identifier. A manifest or image for any other board SHALL be refused.

#### Scenario: Manifest for another board

- **WHEN** the fetched manifest names a board that differs from the running board
- **THEN** the manifest is refused, nothing is downloaded, and the last result is `board_mismatch`

### Requirement: Device Keeps Wall-Clock Time While Online Updates Are On

Certificate validation needs a correct clock. While Online Updates is on and WiFi is connected, the device SHALL synchronize wall-clock time from a network time source on core 0. The device SHALL NOT perform an update check until time has been synchronized since boot; it SHALL never fall back to an unvalidated connection. While Online Updates is off, the device SHALL NOT contact a time server on behalf of this capability.

#### Scenario: Clock not yet set

- **WHEN** a check is due and time has not been synchronized since boot
- **THEN** no connection to the release host is made
- **AND** the last result is `clock_unset` and the check is retried on the failure back-off

#### Scenario: Clock set

- **WHEN** time has been synchronized
- **THEN** checks proceed normally

### Requirement: Check Schedule

While Online Updates is on and the device is connected to WiFi, the device SHALL make its first check no sooner than 10 minutes after boot and SHALL then check every 24 hours with a uniformly random offset of up to ±2 hours chosen per interval, so a fleet that boots together does not contact the host together. After a failed check the next attempt SHALL be delayed by a back-off that starts at 15 minutes, doubles on each consecutive failure, and is capped at 6 hours. A successful check SHALL reset the back-off. The device SHALL NOT check at boot and SHALL NOT retry in a tight loop.

#### Scenario: No check at boot

- **WHEN** the device boots with Online Updates on
- **THEN** no check occurs during the first 10 minutes

#### Scenario: Interval is jittered

- **WHEN** a check completes successfully
- **THEN** the next check is scheduled between 22 and 26 hours later

#### Scenario: Failed check backs off

- **WHEN** consecutive checks fail because the host is unreachable
- **THEN** the delays before the next attempts are 15 minutes, 30 minutes, 1 hour and so on, never exceeding 6 hours

### Requirement: Release Connections Are Validated Over TLS

The device SHALL fetch the manifest and image only over TLS with full certificate-chain and hostname validation against a root-certificate set built into the firmware. It SHALL NOT disable validation for these connections. The release host and trust anchors SHALL be fixed at build time; any build option that substitutes a test host or test trust anchor SHALL be unavailable in release images.

#### Scenario: Certificate failure

- **WHEN** the TLS certificate chain or hostname does not validate
- **THEN** the connection is aborted, nothing is installed, and the last result is `tls_failed`

### Requirement: Redirects Are Restricted

The device SHALL follow at most 3 redirects per request. A redirect SHALL be followed only when its target is HTTPS and its host is an allow-listed GitHub-controlled domain, matched as the exact domain or a subdomain on a label boundary (so `evilgithub.com` does not match `github.com`). Every hop SHALL be validated as above.

#### Scenario: Redirect to an unexpected host

- **WHEN** a response redirects to a non-HTTPS URL or a host outside the allow-list
- **THEN** the redirect is not followed and the last result is `redirect_refused`

#### Scenario: Look-alike host

- **WHEN** a response redirects to `https://evilgithub.com/…`
- **THEN** the redirect is not followed

#### Scenario: Too many redirects

- **WHEN** a request is redirected a fourth time
- **THEN** the request is abandoned

### Requirement: Manifest Is Verified Before It Is Trusted

The device SHALL fetch one signed manifest document of at most 4096 bytes. The device SHALL verify the document's signature over the exact payload bytes, using the trusted public key embedded in the firmware that the document's key identifier names, **before parsing the payload and before downloading any image**. After verification the device SHALL refuse a payload that is not valid, has an unknown schema number, or lacks a required field. Because the whole payload is signed, the version, board, image location, size and digest cannot be altered or relabeled without invalidating the signature.

#### Scenario: Bad signature

- **WHEN** the manifest signature does not verify
- **THEN** the payload is not parsed, no image is downloaded, and the last result is `signature_invalid`

#### Scenario: Unknown key identifier

- **WHEN** the manifest names a key identifier the firmware does not embed
- **THEN** it is refused with `signature_invalid`

#### Scenario: Relabeled manifest

- **WHEN** any byte of a manifest's payload is altered after signing
- **THEN** signature verification fails

#### Scenario: Oversized manifest

- **WHEN** the manifest document exceeds 4096 bytes
- **THEN** the fetch is abandoned and the last result is `manifest_invalid`

#### Scenario: Unknown schema or missing field

- **WHEN** a validly signed payload has an unknown schema number or a missing field
- **THEN** it is refused with `manifest_invalid`

#### Scenario: Manifest not found

- **WHEN** the manifest location returns HTTP 404
- **THEN** nothing is installed, the last result is `not_found`, and the check is retried on the failure back-off

### Requirement: Trusted Keys Are A Set That A Release Can Rotate

The firmware SHALL embed a set of at least two trusted public keys, each with a key identifier, and SHALL accept a manifest signed by any one of them. The set is part of the firmware image, so installing a release replaces it: a release signed by a currently trusted key MAY add keys, remove keys, or both, and after it is installed the device trusts exactly the new set. Rotation therefore needs no mechanism beyond a normal update, over either transport. A key that has been removed SHALL no longer be accepted, and because lower versions are refused, a signed update cannot return the device to firmware that trusted it.

#### Scenario: Signed by the backup key

- **WHEN** the manifest is validly signed by a trusted key other than the primary
- **THEN** it is accepted exactly as one signed by the primary key

#### Scenario: Rotation by release

- **WHEN** the device installs a release, signed by key A, whose embedded set is keys B and C
- **THEN** afterwards a manifest signed by B or C is accepted
- **AND** a manifest signed by A is refused with `signature_invalid`

#### Scenario: Overlap during rotation

- **WHEN** a release adds key C while keeping keys A and B
- **THEN** devices that have installed it accept manifests signed by A, B or C

### Requirement: One Install Path For Both Transports

An online update (pulled from the release host) and a signed LAN upload (pushed by an operator) deliver the same signed manifest and image, and the device SHALL process both through the same steps: manifest signature and validity, board match, version ordering, image size and digest before activation, the updating notice, and the healthy-or-roll-back rule. Only how the bytes arrive, and the rules that concern unattended operation (the Online Updates setting, channel, schedule, idle gate and development-build restriction), differ. The device SHALL record which transport installed the running image.

#### Scenario: Same release, either transport

- **WHEN** the same signed release is delivered once by online update and once by LAN upload to two identical devices
- **THEN** both devices apply the same verification and end up running the same image

#### Scenario: Tampered image over the LAN

- **WHEN** a signed LAN upload carries an image whose digest differs from its manifest
- **THEN** it is refused exactly as an online update would be, and the boot partition is unchanged

#### Scenario: Install source is recorded

- **WHEN** an image is installed
- **THEN** the device records whether it arrived by online update, signed LAN upload, or unsigned LAN upload

### Requirement: Image Is Verified Before Activation

The device SHALL refuse a manifest whose image size exceeds the inactive application slot. While downloading it SHALL stop and discard the download if more bytes arrive than the signed size. It SHALL compute the SHA-256 of the bytes written and SHALL make the new image bootable only when the byte count and digest equal the signed values. Any failure SHALL leave the running image and boot partition unchanged.

#### Scenario: Image does not match signed digest

- **WHEN** the downloaded image's SHA-256 differs from the signed value
- **THEN** the new image is discarded, the boot partition is unchanged, and the last result is `digest_mismatch`

#### Scenario: Image longer than signed size

- **WHEN** the server sends more bytes than the signed size
- **THEN** the download is stopped and discarded

#### Scenario: Image larger than the slot

- **WHEN** the signed size exceeds the inactive application slot
- **THEN** nothing is downloaded and the last result is `manifest_invalid`

#### Scenario: Flash write fails

- **WHEN** writing the image to flash fails
- **THEN** the boot partition is unchanged and the last result is `write_failed`

### Requirement: Installation Is Quiet And Gated

Network I/O and installation SHALL run on core 0 and SHALL NOT block the interface task. Before opening a secure connection the device SHALL pass the same internal-RAM headroom admission and secure-fetch serialization used for album art and lyrics. The device SHALL begin an install only when the user has not interacted with the controller for at least 60 seconds and no album-art or lyrics fetch is in progress; otherwise it SHALL defer and try again later. It SHALL stream the image to the inactive application slot without holding the whole image in memory. After a successful, verified write the device SHALL reboot into the new image. Playback on the speakers is not affected by the controller rebooting.

#### Scenario: User is interacting

- **WHEN** an update is available but the user touched the screen or turned the encoder within the last 60 seconds
- **THEN** the install is deferred and the last result is `deferred_busy`

#### Scenario: Memory headroom is low

- **WHEN** internal RAM stays below the admission threshold for the whole bounded wait
- **THEN** the attempt is abandoned with `memory_wait_gave_up` and retried on the failure back-off

### Requirement: Installation Is Announced On Screen

While an online update image is being downloaded and written, the device SHALL show an updating notice within the display's safe area so the user does not mistake the coming reboot for a fault, and SHALL apply the same display handling it uses during a LAN firmware update. The notice SHALL be drawn by the interface task. Normal interface rendering and the frame-rate gate do not apply while an install is in progress. If the install fails or is aborted, the device SHALL return to the screen it was showing.

#### Scenario: Notice during install

- **WHEN** an image download begins
- **THEN** the updating notice is shown until the device reboots or the install ends

#### Scenario: Failed install restores the screen

- **WHEN** an install fails verification
- **THEN** the notice is removed and the previous screen is shown

### Requirement: One Install At A Time, Never Over An Unconfirmed Image

The device SHALL install at most one firmware image at a time, whichever way it arrives. While one install is in progress, an online update SHALL NOT begin and a LAN upload SHALL be refused. While the running image is still awaiting confirmation, the device SHALL NOT begin any install — online, signed LAN or unsigned LAN — because the inactive slot holds the image the bootloader would roll back to. An online update deferred for either reason SHALL be retried by the normal schedule; a refused LAN upload SHALL say that it can be retried.

#### Scenario: LAN upload during an online install

- **WHEN** an online update is writing an image and a LAN upload arrives
- **THEN** the LAN upload is refused and the online install is unaffected

#### Scenario: Install right after an update

- **WHEN** a LAN upload or online check arrives while the running image is not yet confirmed
- **THEN** nothing is written, the running image and rollback target are untouched, and the upload is refused (or the check deferred) until the image is confirmed

### Requirement: New Image Must Prove Healthy Or Roll Back

A newly installed image SHALL start in a pending-verification state enforced by the bootloader, and the device SHALL NOT confirm it at startup. The image is healthy once WiFi has connected and the interface task has run for 60 seconds; only then SHALL the device confirm it. If the device resets for any reason before the image is confirmed — including a crash or a power cycle — the next boot SHALL run the previous image. An image that has not connected to WiFi SHALL simply remain unconfirmed; the device SHALL NOT reboot itself to force a rollback.

The device SHALL remember a rolled-back version. Because a rollback can have an innocent cause (a power cycle or network outage during the first minute), the device MAY install that same version one more time at a later scheduled check; after a second rollback it SHALL NOT install that version again, and SHALL wait for a strictly newer one. A firmware update over the LAN SHALL clear this memory.

#### Scenario: Healthy first boot

- **WHEN** the new image connects to WiFi and the interface task runs for 60 seconds
- **THEN** the image is confirmed and the last result is `installed`

#### Scenario: Crash before confirmation

- **WHEN** the new image resets before it is confirmed
- **THEN** the next boot runs the previous image
- **AND** the last result is `rolled_back`

#### Scenario: WiFi is down on first boot

- **WHEN** the new image boots and WiFi does not connect
- **THEN** the image stays unconfirmed and keeps running; it is confirmed once WiFi connects and 60 seconds have run

#### Scenario: One retry after a rollback

- **WHEN** a version has been rolled back once and is still the newest available
- **THEN** it may be installed once more at a later scheduled check

#### Scenario: Second rollback blocks the version

- **WHEN** the same version has rolled back twice
- **THEN** it is not installed again; only a strictly newer version is

#### Scenario: LAN update clears the memory

- **WHEN** firmware is installed over the LAN endpoint
- **THEN** the remembered rolled-back version is cleared

### Requirement: Online Update State Is Held In Memory

The device SHALL keep, in memory, whether Online Updates is on, the channel, the time of the last check, the newest version seen, and the last result, so the status endpoint can report them without any network call. The last result SHALL be one of: `none`, `up_to_date`, `installed`, `downgrade_refused`, `channel_mismatch`, `board_mismatch`, `dev_build`, `clock_unset`, `unreachable`, `not_found`, `tls_failed`, `redirect_refused`, `manifest_invalid`, `signature_invalid`, `digest_mismatch`, `write_failed`, `memory_wait_gave_up`, `deferred_busy`, `rolled_back`.

#### Scenario: Result reflects the last attempt

- **WHEN** the most recent check found the device current
- **THEN** the recorded result is `up_to_date`

#### Scenario: No check yet

- **WHEN** no check has run since boot and no rollback occurred
- **THEN** the recorded result is `none`

