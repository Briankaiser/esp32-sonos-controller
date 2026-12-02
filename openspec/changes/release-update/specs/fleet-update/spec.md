## ADDED Requirements

### Requirement: Tool Deploys Signed Releases From A Local Directory Or A Published Release

The tool SHALL deploy a release — the per-board image together with its signed manifest, exactly as produced by the release script — and SHALL accept it from either source: a local release directory, or a published release selected by version or by channel. Both sources SHALL yield the same files and be handled identically from then on. Deploying from a local release directory SHALL require no internet access and no contact with GitHub; only the local network is used.

For each target controller the tool SHALL select the image and manifest for that controller's board, and SHALL send both to the controller. Existing discovery, listing, confirmation, sequencing, verified completion, board matching and abort-on-failure behaviour apply unchanged.

#### Scenario: Deploy from a local release directory with no internet

- **WHEN** the tool is given a local release directory on a machine with no internet access
- **THEN** it deploys that release to the discovered controllers over the LAN
- **AND** it makes no request to GitHub or any other internet host

#### Scenario: Deploy a published release by version

- **WHEN** the tool is given a release version
- **THEN** it downloads that release's images and signed manifests and deploys them

#### Scenario: Deploy the current release of a channel

- **WHEN** the tool is given a channel
- **THEN** it deploys the release that channel's pointer currently names

#### Scenario: Each controller gets its own board's image

- **WHEN** a release contains images for several boards
- **THEN** each controller is sent the image and manifest for its own board

### Requirement: Tool Verifies A Release Before Sending It

Before sending anything to any controller, the tool SHALL verify each manifest's signature against the project's trusted public keys and SHALL verify each image's size and SHA-256 against its manifest. If any check fails the tool SHALL send nothing and exit with a failure.

#### Scenario: Tampered image

- **WHEN** an image's digest differs from its signed manifest
- **THEN** the tool sends nothing to any controller and reports the failure

#### Scenario: Bad signature

- **WHEN** a manifest's signature does not verify
- **THEN** the tool sends nothing to any controller and reports the failure

### Requirement: Unsigned Images Require An Explicit Override

The tool SHALL refuse to deploy a bare firmware image that has no signed manifest unless the operator passes an explicit override option. With the override the tool SHALL say, in the pre-update listing, that the image is unsigned and that signature and version checks are bypassed, and SHALL request the controller's unsigned-upload mode. The override is the supported way to flash development builds, to downgrade, and to recover a fleet if signing keys are lost.

#### Scenario: Bare image without the override

- **WHEN** the tool is given a firmware image with no signed manifest and no override option
- **THEN** it refuses and sends nothing

#### Scenario: Bare image with the override

- **WHEN** the tool is given a firmware image with the override option
- **THEN** the listing states the image is unsigned
- **AND** after confirmation the image is deployed using the controller's unsigned-upload mode

### Requirement: Tool Updates Controllers That Predate Signed Uploads

A controller whose `/status` has no online-update state predates signed uploads. The tool SHALL still verify the release itself, SHALL send such a controller the image alone using the earlier upload form, and SHALL mark the controller as legacy in the listing, so an existing fleet can be brought onto firmware that supports signed uploads.

#### Scenario: Legacy controller

- **WHEN** a discovered controller reports no online-update state
- **THEN** the tool verifies the release locally, sends that controller the image alone, and lists it as legacy
