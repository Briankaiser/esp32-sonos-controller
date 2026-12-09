## Why

After an update, the only thing `/status` says about the installed firmware is its
version string. Two controllers can report the same version and still hold
different bytes (a bare LAN image versus a signed release, a bench build, a
rolled-back slot). To verify that a LAN push and an online pull of one release
leave identical images (release-update task 11.8), and to diagnose update
problems later, the exact image has to be comparable with the digest the release
manifest already carries.

## What Changes

- `GET /status` reports `image_sha256`: the SHA-256 of the running firmware image
  as stored in flash, as 64 lowercase hex characters. It is the same value a
  signed release manifest carries for that image, so a device can be checked
  against its release without any network access from the device.
- The value is computed once, in the background, shortly after boot, and cached;
  until it is ready the field is `null`.
- No change to what the device fetches or installs, no new network traffic, no
  Home Assistant, no Sonos cloud/OAuth API.

## Capabilities

### New Capabilities

### Modified Capabilities
- `web-services`: `/status` reports the SHA-256 of the running firmware image.

## Impact

- New `src/services/image_digest.h/.cpp`; call from the background work already
  running on the art worker (`src/services/release/device/update_task.cpp`).
- `src/services/status.cpp` serves the field; `scripts/heap_log.py` logs it.
- `docs/fleet-update.md` shows how to compare against a release manifest.
- `CHANGELOG.md`: one user-visible line.
