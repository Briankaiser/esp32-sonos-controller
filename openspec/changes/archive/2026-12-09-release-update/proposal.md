## Why

The only way to update a controller today is the LAN tool (`fleet_update.py`),
which needs a machine on the same subnet and a manual run. Devices that are
remote, powered off during an update, or simply forgotten fall behind, and a
widely needed fix cannot be pushed broadly. A pull-based update from GitHub
Releases gives a backup channel that reaches every opted-in device on its own.

This is the first feature that lets the internet change the code a device runs,
so it must be opt-in, authenticated end to end, and unable to brick a device.

## What Changes

- Add a per-device **Online Updates** setting, **off by default**, and a
  **channel** setting (`production` / `prerelease`), both in Settings and NVS.
  Settings also shows the running firmware version.
- When enabled, the device periodically fetches a static, per-board signed
  manifest from the public GitHub repo, and — if a newer, validly signed image
  for its own board exists — downloads and installs it automatically, showing an
  updating notice, then reboots. Update-only: there is no notify-only mode and
  no manual "check now".
- **Downgrade protection:** the device never installs a version lower than, or
  equal to, the one it runs. On `production` it refuses release-candidate
  versions outright. Development builds never self-update.
- **Authenticity:** TLS with real certificate validation (no `setInsecure()`)
  across GitHub's redirect hosts, plus an offline-key ECDSA signature over the
  whole manifest, verified before anything is downloaded; the image digest is
  verified before the image is activated. Primary and backup keys are embedded.
- **Time sync:** the device gains network time sync (it has none today), active
  only while Online Updates is on, because certificate validation needs a clock.
- **Rollback:** a freshly installed image must prove itself healthy or the
  bootloader returns the device to the previous image.
- Add a standardized **release process**: `scripts/release.py` builds every
  board locally from a version tag, checks and signs the images, publishes
  per-board images and manifests to a GitHub Release, and moves the
  `prerelease` / `production` channel pointers. CI builds the same tag as a
  cross-check only and never signs.
- **One flow, two transports.** LAN deployment becomes the push transport for
  the same signed release: `fleet_update.py` deploys a release (from a local
  directory or from GitHub), and `POST /update` verifies it with the same checks
  as an online update. **BREAKING:** a bare unsigned image over the LAN is
  refused unless the operator explicitly asks for unsigned-upload mode.
- A release can be made and deployed over the LAN with no internet or GitHub
  access, and published later from the same files.
- The trusted signing keys are a set that a normal release can rotate.
- Extend `/status` with online-update state and how the running image was
  installed.
- Scope note: GitHub Releases is not Home Assistant and not the Sonos
  cloud/OAuth API, so this stays inside the project's scope boundaries. It is the
  one other outbound dependency (beside lyrics), and it is strictly optional —
  LAN OTA remains the default and the device works with it off.

## Capabilities

### New Capabilities
- `release-update`: on-device opt-in online update — settings persistence,
  channel selection, time sync, check scheduling, version/board/downgrade rules,
  TLS, redirect, signature and digest verification, installation and its
  on-screen notice, rollback, memory admission, held state.
- `release-publishing`: host/CI release process — tag conventions, local builds
  and pre-sign checks, per-board artifacts, signed manifest format, channel
  pointers, offline keys, CI cross-check, and the release script.

### Modified Capabilities
- `settings-screen`: adds the Online Updates control, the Update Channel
  control, and a read-only firmware version entry.
- `web-services`: `GET /status` reports online-update state (cached state
  only); `POST /update` requires a signed manifest by default, with an explicit
  unsigned-upload mode.
- `fleet-update`: deploys signed releases from a local directory or a published
  release, verifies before sending, requires an explicit override for unsigned
  images, and still updates controllers that predate signed uploads.

## Impact

- New: `src/services/release_update.{h,cpp}` (core 0 task), time sync, embedded
  public keys and CA bundle, updating notice, `scripts/release.py`,
  `.github/workflows/release.yml`, `scripts/mock_release_server.py`, native tests.
- Changed: `src/services/prefs.*` (two keys), settings screen, `/status`
  handler, `platformio.ini` (cert bundle, bench env), startup image confirmation
  (now deferred until healthy — this also applies to LAN-flashed images),
  `AGENTS.md` and `openspec/config.yaml` scope notes.
- Flash: certificate bundle costs on the order of 100–150 KB; the 16 MB
  `default_16MB.csv` layout has two 6.4 MB app slots.
- Operational: two signing keys must be generated and kept offline; releases are
  built and signed on the maintainer's machine; the repository needs its first
  version tag before any device can self-update.
- `scripts/fleet_update.py` and `src/services/ota.cpp` are reworked onto the
  shared release format and install path; the board-tagged image convention and
  embedded version marker are reused. Existing habits change: pushing a bare
  `.bin` now needs the override flag.
