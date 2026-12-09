# release-publishing Specification

## Purpose
TBD - created by archiving change release-update. Update Purpose after archive.
## Requirements
### Requirement: Releases Use Semantic Version Tags With A Channel

A release SHALL be identified by a git tag `vMAJOR.MINOR.PATCH` (production) or `vMAJOR.MINOR.PATCH-rc.N` (prerelease). The version is the tag without its leading `v`. The release process SHALL refuse a tag that is not of one of these forms, a version that is not strictly greater than every version already tagged or published on the same channel, and a release cut from a dirty tree or from a commit that is not on `main`.

A production release SHALL be built from its own production tag. It is a new build, not a re-labeling of a release-candidate image, because the version is embedded in the image.

#### Scenario: Malformed tag refused

- **WHEN** a release is requested for version `1.3`
- **THEN** the process refuses and publishes nothing

#### Scenario: Non-increasing version refused

- **WHEN** a production release is requested at or below the latest published production version
- **THEN** the process refuses and publishes nothing

#### Scenario: Dirty tree refused

- **WHEN** a release is requested with uncommitted changes
- **THEN** the process refuses and publishes nothing

### Requirement: Released Images Are Built Locally And Checked

The release script SHALL build every board env in the release matrix on the maintainer's machine from the exact tag, and those local builds SHALL be the images that are signed and published. Before signing, the script SHALL confirm for each image that the firmware version embedded in the image equals the release version, that the embedded board identifier equals the board env it was built for, and that the image contains no test-host or test-trust-anchor build option. Any failure SHALL abort the release with nothing published.

#### Scenario: Embedded version differs from the tag

- **WHEN** a built image reports a version other than the release version (for example a commit hash because tags were unavailable)
- **THEN** the release is aborted and nothing is published

#### Scenario: Test hooks present

- **WHEN** a built image contains the test-host or test-trust-anchor option
- **THEN** the release is aborted and nothing is published

### Requirement: Every Board Is Built And Published Separately

A release SHALL publish, per board, one firmware image named `opensonos-<board>-<version>.bin` and one signed manifest, where `<board>` is the PlatformIO env name and matches the `board` value the firmware reports. A board whose build fails SHALL fail the whole release; a partial release SHALL NOT be published.

#### Scenario: One board fails to build

- **WHEN** any board env fails to build
- **THEN** no release is published for any board

#### Scenario: Per-board assets

- **WHEN** release `1.3.0` is published for boards `crowpanel_21_round` and `ref_rect_stub`
- **THEN** the release carries `opensonos-crowpanel_21_round-1.3.0.bin` and `opensonos-ref_rect_stub-1.3.0.bin` and a signed manifest for each

### Requirement: Signed Manifest Format

A signed manifest SHALL be a single document: a first line naming the format version, the key identifier and the base64 signature, followed by the payload. The payload SHALL be a JSON object with `schema` (integer), `version`, `board`, `url` (HTTPS URL of the image asset), `size` (bytes) and `sha256` (lowercase hex of the image). The signature SHALL be ECDSA P-256 with SHA-256 over the exact payload bytes as published. The whole document SHALL NOT exceed 4096 bytes.

#### Scenario: Payload fields

- **WHEN** a manifest is produced for board `crowpanel_21_round` at `1.3.0`
- **THEN** its payload names that version and board, the image URL, and the image's exact size and SHA-256

#### Scenario: Signature covers the payload bytes

- **WHEN** any payload byte of a published manifest is changed
- **THEN** the signature no longer verifies

### Requirement: Channel Pointers Are Static Assets

For each channel the process SHALL maintain a fixed, non-versioned release (`channel-production`, `channel-prerelease`) whose assets are the per-board signed manifests at a stable URL, so a device fetches its manifest with a single HTTPS GET and never calls the GitHub API. A production release SHALL update both pointers; a prerelease SHALL update only the prerelease pointer. The production pointer SHALL never name a prerelease version. Pointers SHALL be updated only after every versioned asset has been uploaded and re-downloaded with a matching digest, so a pointer never names a missing or corrupted image.

#### Scenario: Production release moves both pointers

- **WHEN** production `1.3.0` is published
- **THEN** both `channel-production` and `channel-prerelease` manifests name `1.3.0`

#### Scenario: Prerelease moves one pointer

- **WHEN** `1.4.0-rc.1` is published
- **THEN** only `channel-prerelease` names `1.4.0-rc.1`; `channel-production` is unchanged

#### Scenario: Upload verification fails

- **WHEN** a re-downloaded image's digest differs from the signed digest
- **THEN** no pointer is moved

### Requirement: Signing Uses Offline Keys

Manifests SHALL be signed with a private key held only on the maintainer's machine, never in the repository, CI secrets or any hosted service. At least one backup keypair SHALL exist whose private key is stored separately and offline and whose public key is embedded in the firmware alongside the primary. The trusted key set is changed only by a release whose firmware embeds the new set; the process for rotating keys SHALL be documented, including keeping the outgoing key trusted for at least one release so devices can cross over. The script SHALL verify each signature against the public keys embedded in the firmware source before uploading.

#### Scenario: Signature checked before upload

- **WHEN** the script produces a manifest
- **THEN** it verifies the signature against the firmware's embedded public key and aborts if verification fails

### Requirement: CI Cross-Checks A Release Build

On a release tag, CI SHALL build every board env with tags available to the build and SHALL publish each image's SHA-256 as a build result. The release script SHALL compare these with the local build's digests and report any difference. A difference, or CI results not being available, SHALL be reported as a warning and SHALL NOT block the release. CI SHALL NOT sign or publish release assets.

#### Scenario: Digests match

- **WHEN** CI's digest for a board equals the local build's digest
- **THEN** the script reports the match

#### Scenario: Digests differ

- **WHEN** CI's digest for a board differs from the local build's
- **THEN** the script prints a warning naming the board and continues

### Requirement: A Release Is Made Once, Then Published Or Deployed

Making a release and publishing it SHALL be separate steps. Making a release — tagging, building every board, checking, and signing — SHALL produce a local release directory holding each board's image and signed manifest, and SHALL require no internet access and no contact with GitHub. That directory is the release: publishing SHALL upload exactly those files without rebuilding or re-signing, and a LAN deployment SHALL use exactly those files. A release MAY therefore be deployed over the LAN before it is published, or without ever being published, and the images devices receive are byte-identical whichever way they are delivered.

#### Scenario: Release made with no internet

- **WHEN** a release is made on a machine with no internet access
- **THEN** the local release directory is produced with signed manifests for every board
- **AND** no request is made to GitHub

#### Scenario: Publish later uses the same bytes

- **WHEN** a release made earlier is published
- **THEN** the uploaded images and manifests are the files in the local release directory, unchanged

#### Scenario: Deployed but never published

- **WHEN** a release is deployed over the LAN and not published
- **THEN** channel pointers are unchanged and devices that pull updates are unaffected

### Requirement: One Command Per Release Kind

The repository SHALL provide `scripts/release.py` with `prerelease` and `production` subcommands that make a release and then publish it, an option to stop after making it, a `publish` subcommand that publishes a release made earlier, and a `--dry-run` option that builds, checks, signs and validates while leaving no tag, release or pointer behind. A production release SHALL require `CHANGELOG.md` to carry an entry for that version.

#### Scenario: Dry run publishes nothing

- **WHEN** the script runs with `--dry-run`
- **THEN** no tag is pushed and no release or pointer is created or changed

#### Scenario: Production without a changelog entry

- **WHEN** a production release is requested and `CHANGELOG.md` has no entry for it
- **THEN** the process refuses and publishes nothing

