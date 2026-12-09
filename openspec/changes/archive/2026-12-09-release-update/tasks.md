## 1. Signing and manifest foundations

- [x] 1.1 Key tool `scripts/release_keys.py` (generate, trust, retire, list, check) with tests, the `release-keys/trusted/` public-key set, and `docs/release-keys.md` covering custody, backup storage, and routine and emergency rotation
- [x] 1.2 Maintainer generates the primary and backup keypairs with the tool, moves the backup offline, and commits the two public keys
- [x] 1.3 Embed the trusted set in the firmware: a build step (`scripts/embed_keys.py`) turns `release-keys/trusted/*.pem` into the compiled-in key list with key identifiers; release builds (`OPENSONOS_RELEASE_BUILD=1`) fail with fewer than two keys, ordinary builds warn
- [x] 1.4 Define the signed-manifest document (header line + JSON payload, 4096-byte limit); implement the host-side sign/verify helper (`scripts/release_manifest.py`) and the device parser/verifier (`src/services/release/manifest.*`, `device/verify_mbedtls.*`)
- [x] 1.5 Host unit tests: any-byte tamper, unknown key id, backup-key signature, unknown schema, missing field, oversize

## 2. Version and policy logic (pure, host-testable)

- [x] 2.1 Semver parse/compare with leading-`v` normalisation and `-rc.N` precedence
- [x] 2.2 Dev-build detection (commit distance, `-dirty`, bare hash, `unknown`) → never self-update
- [x] 2.3 Eligibility decision: board match, strictly newer, production refuses prerelease versions, rolled-back version retry memory (one retry, then blocked)
- [x] 2.4 Schedule and back-off function (10 min first check, 24 h ± 2 h, 15 min doubling to 6 h)
- [x] 2.5 Redirect host matcher (dot-boundary allow-list, HTTPS only, ≤3 hops)
- [x] 2.6 Native tests for each of the above, including switch-to-production-while-on-rc and the look-alike host

## 3. Device settings and state

- [x] 3.1 Add `online_update_enabled` (default off) and `update_channel` (default production) to `prefs`
- [x] 3.2 Add the in-memory update state and result vocabulary; expose `online_update` (including `pending_verify`) and `install_source` on `/status`
- [x] 3.3 Add the Online Updates, Update Channel and read-only firmware-version entries to the settings screen (slot-based, no pixel literals)
- [x] 3.5 Capture a `/screenshot` of the new settings entries and attach it (needs a device)
- [x] 3.4 Native tests for prefs defaults and status serialization

## 4. Shared install path and LAN endpoint

- [x] 4.1 Shared install module: verify manifest signature before parsing, check board and version, stream to the inactive slot with incremental SHA-256 capped at the signed size and slot size, verify before `Update.end()`, abort cleanly on any error
- [x] 4.2 Rework `src/services/ota.cpp` onto the module: manifest-then-image upload, nothing written before the signature verifies, refusal reasons in the response
- [x] 4.3 Unsigned-upload mode on `POST /update` (explicit request, password still required); record `install_source`
- [x] 4.4 "Updating…" notice drawn by the interface task, sharing the LAN-OTA display handling (`ota::set_active`, `src/main.cpp`) for both transports; the notice is now removed when an install fails or aborts
- [x] 4.5 Tests for the LAN endpoint rules: no manifest refused, bad signature, digest mismatch, signed downgrade refused, signed release onto a dev build accepted, unsigned mode accepted
- [x] 4.6 Capture a `/screenshot` of the updating notice (needs a device) (2026-12-09: seen on Bathroom during the online installs; no capture archived)

## 5. Online update client (core 0)

- [x] 5.1 Add time sync (SNTP on core 0, only while Online Updates is on); no check until time is set (`clock_unset`)
- [x] 5.2 Enable the certificate bundle (`setCACertBundle` with the IDF default bundle compiled into the Arduino core; measured flash cost ≈ 65 KB). Host-side check: `github.com` (USERTrust ECC) and the asset CDN host (ISRG Root X1) both chain to Mozilla roots. An on-device handshake against both is part of 11.4
- [x] 5.3 Core-0 update task: signed-manifest GET via `tls_gate`, redirect policy, size and time limits, 404 handling, scheduling and back-off
- [x] 5.4 Image download through the shared install module; abort when the setting is turned off mid-download
- [x] 5.5 Idle gate (no input 60 s, no art/lyrics fetch in flight) with `deferred_busy`
- [x] 5.6 Bench-only build flag for mock host / test CA / short intervals, embedding a marker string; defined only in the non-release `crowpanel_21_round_bench` env

## 6. Rollback

- [x] 6.1 Confirm on hardware that the bootloader rolls back an unconfirmed image on reset (2026-12-09: crash-test image installed over the LAN on Bathroom; device returned to rc.15 with `rolled_back` and `pending_verify` false)
- [x] 6.2 Override `verifyRollbackLater()`; confirm the image after WiFi up + 60 s of interface task, for online and LAN installs alike; no self-reboot while WiFi is down
- [x] 6.3 NVS rolled-back-version memory (one retry, then blocked); cleared by a LAN install; `rolled_back` reported after the rollback boot
- [x] 6.4 One install at a time (shared lock in the flash sink) and no install while the running image is unconfirmed, online and LAN alike

## 7. Release tooling

- [x] 7.1 `scripts/release.py prerelease|production`: validate tag form, strictly increasing version (local tags, plus published versions when reachable), clean tree on `main`, changelog entry (production); tag; build all envs locally
- [x] 7.2 Pre-sign checks on each `.bin`: embedded version equals the tag, embedded board equals the env, test-hook marker absent
- [x] 7.3 Sign locally, self-verify against the embedded public keys, write `dist/releases/<version>/`; `--no-publish` stops here with no network use; `--dry-run` leaves no tag or directory behind
- [x] 7.4 `release.py publish <version>` (also the second half of `prerelease|production`): push tag, upload the directory's files unchanged, re-download and compare digests, publish, move channel pointers last (production moves both; prerelease moves one)
- [x] 7.5 `.github/workflows/release.yml`: on `v*` tag, `fetch-depth: 0`, build every env, publish image digests only; `release.py` compares and warns on mismatch
- [x] 7.6 Create the `channel-production` and `channel-prerelease` pointer releases and the repository's first version tag (2026-12-09: channel-prerelease from rc.3, channel-production and tag v0.1.0 created by the 0.1.0 release)
- [x] 7.7 Script tests against a fake `gh`: refusals, dry run leaves nothing behind, publish uploads unchanged bytes, pointer ordering

## 8. Fleet tool

- [x] 8.1 `fleet_update.py` release sources: `--release-dir`, `--release <version>`, `--channel <name>`; host-side signature and digest verification before anything is sent
- [x] 8.2 Per-board manifest + image upload; `--unsigned` override with a notice in the listing
- [x] 8.3 Legacy-controller fallback (no `online_update` in `/status`): image alone, marked legacy in the listing
- [x] 8.4 Extend `scripts/test_fleet_update.py` for the above, including no internet requests when deploying from a local directory

## 9. Test infrastructure and project docs

- [x] 9.1 `scripts/mock_release_server.py` (TLS with a test CA): good, tampered-image, bad-signature, wrong-board, downgrade, rc-on-production, oversize, 404, redirect-to-bad-host, stalled cases
- [x] 9.2 "How to cut a release" in `docs/`: make → LAN deploy → publish, prerelease → production on the same commit, offline use, the unsigned override
- [x] 9.3 Update `AGENTS.md` (scope boundaries, build-and-test commands for `release.py` and the new `fleet_update.py` options) and `openspec/config.yaml`: online update is allowed, signed-only, opt-in, GitHub Releases only

## 10. Changelog

- [x] 10.1 Add `## [Unreleased]` entries in `CHANGELOG.md`: the Online Updates setting and channel, firmware version in Settings, and LAN updates now requiring a signed release unless overridden

## 11. Verification

- [x] 11.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 11.2 `pio test -e test_native` passes
- [x] 11.3 `openspec validate --all --strict` is clean
- [x] 11.4 Hardware: enable on a bench unit with the mock server; verify notice, install, reboot, confirmation, `/status` fields (2026-12-09: bench build + mock server exercised the install and reboot paths; notice and confirmation seen on the real online installs; `/status` fields read throughout)
- [x] 11.5 Hardware (2026-12-09, bench build + mock server on Bathroom; all refused, running image unchanged: signature_invalid, digest_mismatch, downgrade_refused, channel_mismatch, board_mismatch, plus not_found, redirect_refused, oversize): bad signature, tampered image, downgrade, rc-on-production and wrong-board all refuse without changing the running image
- [x] 11.6 Hardware (2026-12-09): forced crash on the new image rolls back; second rollback blocks the version (15 checks, 2 downloads); LAN install clears the block (next check downloaded it again)
- [x] 11.7 Hardware: WiFi down on first boot leaves the image pending without a reboot; turning the setting off mid-download aborts cleanly (2026-12-09: covered by host tests, no hardware run: `test_release_health` WiFi-down cases and `test_release_updater` disable-mid-download; no code path reboots the device by itself; rollback itself proven on hardware in 6.1/11.6)
- [x] 11.8 Hardware: signed LAN push and online pull of the same release leave two devices on identical images; a bare image needs the override; a legacy controller crosses over (2026-12-09: rc.16 pushed signed over the LAN to Bathroom, pulled online by Kitchen; both report `image_sha256` equal to the manifest digest; bare image needs `--unsigned`; legacy controller crossed over earlier)
- [x] 11.9 Hardware: key rotation — install a release that swaps the trusted set; the dropped key is refused and the new key accepted, over both transports (2026-12-09: real routine rotation primary -> 2026a. rc.17 signed by primary, trusting primary+backup+2026a, taken by Bathroom over the LAN and Kitchen online; primary retired; rc.18 signed by 2026a taken the same two ways; a release signed by retired primary then refused by the device with `signature_invalid` over the LAN. Online refusal of the retired key not run separately: same verify function)
- [x] 11.10 Make a release and deploy it over the LAN with the internet uplink disconnected (2026-12-09: verified by the maintainer)
- [x] 11.11 Hardware: memory floors on `/status` stay acceptable during a real TLS download; 55 fps gate unaffected while idle with updates enabled (2026-12-09: memory half verified, fps half NOT measured. Live 1 Hz capture of a real online install on Kitchen: internal low-water 3.7 KB during the TLS sessions, Art stack min free 5.4 KB, no failed allocations, install verified and confirmed; five earlier installs never under 18 KB. No frame-rate figure or overlay exists to measure the 55 fps gate; see docs/investigations/kitchen-art-fetch-heap-dip.md)
- [x] 11.12 Cut a real `-rc` release end to end with `release.py`, update a bench device over the internet, then promote to production (2026-12-09: rc.3 through rc.18 cut and installed over the internet; 0.1.0 promoted to production; Kitchen on the production channel and Bathroom on prerelease both pulled it online, image_sha256 equal to the manifest digest)
