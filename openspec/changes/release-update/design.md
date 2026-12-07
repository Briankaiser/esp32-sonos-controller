## Context

Controllers sit on home networks and are updated today only over LAN
(`fleet_update.py` → `POST /update`). Online update adds an internet-originated
code path, so trust and not-bricking dominate the design.

Facts checked in the repo (2026-12-02):

- TLS is memory-hungry: internal RAM is 61–75 KB idle; `tls_gate` serializes
  HTTPS and waits for headroom; mbedTLS buffers live in PSRAM.
- Art and lyrics use `setInsecure()`. That must not be reused here.
- **The firmware never sets the clock** — no SNTP/`configTime` anywhere in `src`.
- **The repo has no git tags.** `fw_version.py` uses `git describe --tags
  --always --dirty`, which today yields a bare hash. CI's `actions/checkout@v4`
  is shallow and fetches no tags.
- **Native app rollback is compiled in.** `CONFIG_APP_ROLLBACK_ENABLE` is in the
  `qio_opi` sdkconfig, and `initArduino()` confirms a pending image at startup
  unless the weak `verifyRollbackLater()` is overridden. Bootloader behaviour is
  not yet confirmed on hardware.
- Partition table `default_16MB.csv`: two 6.4 MB app slots plus `otadata`.
- `src/main.cpp:338` special-cases the display while a LAN OTA is active
  (`ota::is_active()`).

## Decisions

- **Manifest discovery via static assets, not the GitHub API.** Two fixed
  releases, `channel-production` and `channel-prerelease`, hold
  `manifest-<board>.signed` at
  `https://github.com/Briankaiser/esp32-sonos-controller/releases/download/channel-<channel>/manifest-<board>.signed`.
  This avoids the 60 req/h unauthenticated API limit and release-list parsing.
  (`releases/latest` was rejected: it skips prereleases.) Replacing a pointer
  asset is not atomic, so a device may briefly see 404; that is `not_found` and
  retried on back-off.
- **Sign the exact bytes; one document, one GET.** The signed manifest is a
  header line `opensonos-manifest 1 <key_id> <base64-signature>\n` followed by
  the JSON payload. The signature (ECDSA P-256 / SHA-256) is over the payload
  bytes as published. The device verifies, then parses. This replaces the
  earlier field-concatenation string: it covers `schema` and `url` too and
  removes canonicalization as a bug source. A single document (rather than a
  separate `.sig` asset) costs one TLS handshake instead of two and cannot be
  half-updated. P-256 because mbedTLS, already linked, verifies it.
- **One flow, two transports.** Make (tag → build → check → sign) → local release
  directory `dist/releases/<version>/` → optionally publish → deliver by pull
  (online) or push (LAN) → one device install path. `fleet_update.py` stops being
  a "push any `.bin`" tool and becomes the push transport for the same signed
  release: it takes `--release-dir` (local, no internet), `--release <version>`
  or `--channel <name>` (downloaded from GitHub), verifies signature and digest
  host-side, and sends manifest + image per board. On the device, `ota.cpp`'s
  upload handler and the online task both feed a shared install module
  (verify manifest → check board/version → stream with hash → activate →
  pending-verify). `POST /update` takes the manifest as the first multipart part
  so the signature is checked before any flash write. Wire format: a multipart
  upload with a `manifest` part followed by an `image` part (the `image` part is
  refused if no verified manifest preceded it); unsigned-upload mode is the
  request header `X-OTA-Unsigned: 1` with a single image part. The rules live in
  `release::LanUpload` (host-tested); `ota.cpp` only adapts the web server's
  upload callbacks to it, and refusals return HTTP 400 with
  `<result>: <reason>`.
- **LAN is signed by default, with an explicit override.** A request header
  selects unsigned-upload mode (`fleet_update.py --unsigned <bin>`); password
  still required. That one mode covers dev builds, downgrades and key-loss
  recovery. Signed LAN pushes enforce signature, board, digest and
  no-downgrade, but not channel, the Online Updates toggle, the idle gate or the
  dev-build restriction — those exist for unattended operation, and here an
  operator chose the release. Legacy controllers (no `online_update` in
  `/status`) get the image alone via the old upload form after host-side
  verification; that is how the fleet crosses over.
- **Offline-capable.** Making a release and deploying it over the LAN needs no
  GitHub or internet: tags are local until pushed, the strictly-increasing check
  uses local tags (plus published versions when reachable), and
  `release.py publish <version>` later uploads the same directory unchanged.
  Caveat: PlatformIO must already have its toolchain and libraries cached; a
  first-ever build on a machine needs the internet.
- **Trusted key set, rotated by release.** The firmware embeds a list of public
  keys (two to start: primary and backup), selected by `key_id`. The source of
  the list is `release-keys/trusted/<key_id>.pem` (public, committed), managed
  by `scripts/release_keys.py`; private keys live outside the repository in
  `~/.opensonos/keys/`, passphrase-encrypted. Procedures are in
  `docs/release-keys.md`. The list is
  compiled in, so rotation is just a release: sign with a currently trusted key
  an image whose list differs. Routine rotation is two steps — release N adds
  the new key (old still trusted), release N+1 drops the old — so devices that
  skip a release can still cross over. Emergency (primary compromised): sign
  with the backup a release that drops the primary. Limits, stated plainly:
  a device only stops trusting a key once it installs the release that drops it,
  so devices with Online Updates off need a LAN push; and if every trusted
  private key is lost, the only path is the unsigned LAN override. Downgrade
  refusal stops a signed update from restoring firmware that trusted a dropped
  key.
- **Channel enforced on the device.** The signature does not bind a manifest to
  a channel, so someone with repo write access could copy a signed `-rc`
  manifest onto the production pointer. The device therefore refuses any
  prerelease-suffixed version while on `production`. The reverse copy
  (production manifest on the prerelease pointer) is the intended behaviour.
- **Local build is the release build.** `scripts/release.py` builds every env
  locally from the tag and signs those images. CI builds the same tag and
  publishes digests only; `release.py` compares and warns on mismatch (PlatformIO
  builds are not guaranteed byte-identical across machines, so a mismatch does
  not block). Rationale: signing artifacts fetched from CI would mean a
  compromised repo or workflow gets its binary signed; with a local build the
  offline key and the bytes it signs are both under the maintainer's control.
  Residual trust: the maintainer's machine and the source at the tag.
- **Version discipline.** Versions normalise by stripping one leading `v`. The
  device self-updates only when its own version is exactly `X.Y.Z` or
  `X.Y.Z-rc.N`; anything else (commit distance, `-dirty`, bare hash, `unknown`)
  is a dev build. Consequence: until the first tag exists every build is a dev
  build, and a release built without tags would silently opt itself out. So
  `release.py` reads the `OPENSONOS_FW_VERSION:` marker out of each `.bin` and
  aborts unless it equals the tag; the release workflow uses `fetch-depth: 0`.
- **Production is a rebuild.** The version is embedded, so `1.3.0` is a new
  build from the `v1.3.0` tag, not the `-rc` binary re-labeled. Practice: tag
  production on the same commit as the last accepted `-rc`, so the only delta is
  the version string.
- **TLS validation.** ESP-IDF certificate bundle via
  `WiFiClientSecure::setCACertBundle`, not a single pinned root, because GitHub
  redirects release assets to a CDN host whose chain can differ and rotate.
  Redirects: ≤3, HTTPS only, host equal to or a dot-boundary subdomain of
  `github.com` / `githubusercontent.com`. `githubusercontent.com` serves
  arbitrary users' content; that is acceptable because the signature, not the
  host, is the authenticity control. The bundle is the IDF default one already compiled into the Arduino core's
  `libmbedtls` (no vendored cert file); it measured ≈ 65 KB of flash and moves with
  the platform version, not with our releases.
- **Time.** New: SNTP via `configTime` on core 0, started only while Online
  Updates is on (off means no new outbound traffic). No check before time is
  set; result `clock_unset`.
- **No test backdoor in releases.** Host and trust anchors are compile-time
  constants. A bench-only env (`crowpanel_21_round_bench`, never in the release matrix) may point at
  the mock server and trust a test CA; when set, the image embeds a marker string. `release.py` aborts if any
  image contains the marker, and the flag is defined only in a non-release env.
- **Where it runs.** A dedicated core-0 task, idle unless enabled. It takes the
  existing `tls_gate`, then streams the response into `Update` with a small heap
  buffer, hashing as it writes, capped at the signed size (itself capped at the
  slot size). State reaches the UI and `/status` through the existing
  queue/cached-state pattern.
- **When it installs, and what the user sees.** Idle gate: no input for 60 s, no
  art/lyrics fetch in flight; otherwise `deferred_busy` and retry on back-off.
  During the download the interface task shows an "Updating…" notice (slot-based,
  inside the safe area) and the display handling already used for LAN OTA is
  shared rather than duplicated — flash writes can disturb the RGB panel. The
  55 fps gate does not apply during an install. Turning the setting off aborts a
  download; after `Update.end()` succeeds the reboot proceeds.
- **Rollback: bootloader-native.** Override `verifyRollbackLater()` to return
  true so the image stays `PENDING_VERIFY`; call
  `esp_ota_mark_app_valid_cancel_rollback()` after WiFi is up and the interface
  task has run 60 s. Any reset before that makes the bootloader boot the previous
  slot. This replaces the earlier NVS boot-counter design, which ran inside the
  new image and so could not recover an image that crashed before reaching it.
  Native rollback gives one unconfirmed boot, not N, so innocent causes (power
  cycle or router outage in the first minute) can roll back a good image. Hence:
  no self-reboot when WiFi is down (image just stays pending), and NVS keeps
  `{version, rollback_count}` so the same version gets one more attempt and is
  blocked after a second rollback. A LAN flash clears that record. LAN installs,
  signed or unsigned, go through the same pending-verify and health
  confirmation.
- **Schedule.** First check ≥10 min after boot; then 24 h ± 2 h uniform; failure
  back-off 15 min doubling, capped at 6 h. A bench build flag shortens these.
  No runtime "check now" — update-only by decision.
- **Settings.** Two NVS keys (`ou_on` default 0, `ou_chan` default production),
  entries following the lyrics-toggle pattern, plus a read-only firmware-version
  entry. No pixel literals; slot-based.
- **`/status`.** Field shape is defined once, in `web-services`; the result
  vocabulary is defined once, in `release-update`.
- **Release flow (`release.py prerelease|production [--no-publish] [--dry-run]`,
  `release.py publish <version>`).** *Make* (offline): validate (tag form,
  strictly increasing, clean tree on `main`, changelog entry for production) →
  tag locally → build all envs → check embedded version, board and absence of
  the test marker → sign → self-verify against the embedded public keys → write
  `dist/releases/<version>/`. *Publish* (online): push tag → upload that
  directory's images and manifests to the versioned release → re-download and
  compare digests → compare CI digests (warn only) → publish → move channel
  pointers last. `--no-publish` stops after *make*; `--dry-run` also removes the
  local tag and directory.
- **Testing.** Native tests: semver ordering and normalisation, dev-build and
  channel rules, signed-manifest parsing and limits, redirect host matching,
  schedule/back-off, rollback retry memory. `scripts/mock_release_server.py`
  serves good, tampered, wrong-board, downgrade, bad-signature, oversize, 404 and
  bad-redirect cases over TLS with a test CA, for bench builds only.

## Risks / Trade-offs

- **Heap pressure during a TLS download** — mitigated by `tls_gate`, PSRAM TLS
  buffers, idle gating, bounded retry; verify `/status` memory floors during an
  install.
- **Bricking** — mitigated by signature and digest before activation, dual app
  slots and bootloader rollback. An image that runs healthy for 60 s yet is
  broken cannot be auto-recovered; LAN update remains the escape.
- **False rollback** from a power cycle or outage in the first minute — bounded
  by the one-retry rule.
- **Maintainer machine is the trust root** — both keys and the release build live
  there. Accepted at this fleet size.
- **Freeze attack** — whoever controls the pointer can withhold a newer manifest;
  they cannot install anything unsigned or older. Accepted.
- **GitHub availability or host changes** — failure is silent and retried; the
  device behaves normally.

## Migration

Existing devices get the feature through one LAN update; online updates stay off
until the user enables them. The repository needs its first version tag before
any device can self-update. First releases should be cut as `-rc` and verified
on bench units (including deliberate bad-signature and rollback tests) before
the first production tag.

## Open Questions

- Does the pioarduino-built bootloader actually roll back a `PENDING_VERIFY`
  image on reset? Config says yes; confirm on hardware (task 6.1) before relying
  on it.
- Should `ref_rect_stub` images be published, or only boards with real hardware?
  Default: publish all matrix envs.
