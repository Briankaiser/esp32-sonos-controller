# fleet-update Specification

## Purpose
Host-side tooling that discovers OpenSonos controllers on the local network via
their `/status` endpoint and applies a firmware update to every controller
sequentially — with operator confirmation, per-device verification, and
abort-on-failure — so updating a fleet of controllers is one safe command
instead of a manual per-device `curl`.
## Requirements
### Requirement: Tool Discovers Controllers by Scanning the Local Subnet

The tool SHALL scan a local IPv4 subnet for OpenSonos controllers by issuing
`GET /status` to hosts on the subnet and treating a host as a controller only
when the response is valid JSON whose `device` field equals
`"opensonos-controller"`. The tool SHALL determine the subnet to scan
automatically (from the host's own network configuration) and SHALL also accept
an explicitly supplied subnet or CIDR. The scan SHALL probe hosts concurrently
so a typical `/24` completes in seconds, and SHALL use a short per-host timeout
so unreachable addresses do not stall the scan. Hosts that do not respond, that
respond with non-JSON, or whose `device` marker does not match SHALL be silently
ignored.

For each discovered controller the tool SHALL record, from its `/status`
response, at least its IP address, home room name, firmware version, and board
identifier (the `board` field). When a controller's response omits the `board`
field — a legacy controller predating board reporting — the tool SHALL record
its board identifier as unknown rather than dropping the controller from the
discovered set.

To avoid silently missing a controller that is only briefly unresponsive (for
example rebooting, busy, or mid-DHCP) during a single scan, the tool SHALL run
the scan more than once by default and SHALL treat the union of all passes as the
discovered set. The number of passes SHALL be configurable.

#### Scenario: Controllers on the subnet are discovered

- **WHEN** the tool scans a subnet on which one or more controllers are reachable
- **THEN** each host returning a `/status` JSON body with
  `device` == `"opensonos-controller"` is collected as a discovered controller
- **AND** its IP, home room name, firmware version, and board identifier are
  recorded from the response

#### Scenario: A controller that does not report a board is recorded as unknown

- **WHEN** a discovered controller's `/status` response has no `board` field
- **THEN** the tool still collects it as a discovered controller
- **AND** records its board identifier as unknown

#### Scenario: Non-controllers are ignored

- **WHEN** a scanned host does not respond, returns non-JSON, or returns JSON
  whose `device` field is absent or not `"opensonos-controller"`
- **THEN** the tool does not treat that host as a controller
- **AND** the scan continues without error

#### Scenario: A briefly-unresponsive controller is still discovered

- **WHEN** a controller responds to `/status` on at least one discovery pass but
  not on another
- **THEN** the tool includes it in the discovered set via the union of passes
- **AND** it is not silently dropped from the fleet

### Requirement: Tool Lists Discovered Controllers Before Any Update

Before sending any firmware, the tool SHALL present the operator with the list
of discovered controllers, ordered by home room name and then by IP address.
Each listed controller SHALL show at least its home room name, its IP address,
and its current firmware version. When no controllers are found, the tool SHALL
report that none were found and exit without attempting any update.

#### Scenario: Discovered controllers are listed by name then IP

- **WHEN** the scan finds one or more controllers
- **THEN** the tool prints them ordered by home room name, then by IP address
- **AND** each line shows the home room name, IP address, and firmware version

#### Scenario: No controllers found

- **WHEN** the scan finds no controllers
- **THEN** the tool reports that no controllers were found
- **AND** the tool exits without sending any firmware

### Requirement: Tool Confirms Before Sending Updates

The tool SHALL obtain explicit operator confirmation after listing the
controllers and before sending firmware to the first device. Confirmation MAY be
given interactively at a yes/no prompt, or, for unattended runs, non-interactively
by passing an explicit confirmation flag (e.g. `--yes`). Absent confirmation — the
operator declines at the prompt, or the run is non-interactive and the flag was
not given — the tool SHALL exit without updating any device. The tool SHALL NOT
proceed to flash on a bare invocation with no confirmation.

#### Scenario: Operator confirms the update interactively

- **WHEN** the operator confirms at the yes/no prompt after reviewing the list
- **THEN** the tool proceeds to update the controllers

#### Scenario: Operator declines the update

- **WHEN** the operator declines at the confirmation prompt
- **THEN** the tool exits without sending firmware to any device

#### Scenario: Confirmation given non-interactively

- **WHEN** the operator passes the explicit confirmation flag (e.g. `--yes`)
- **THEN** the tool proceeds to update the controllers without prompting

#### Scenario: No confirmation available

- **WHEN** the run is non-interactive (no prompt possible) and no confirmation
  flag was given
- **THEN** the tool exits without sending firmware to any device

### Requirement: Tool Authenticates OTA Uploads Without Exposing the Password

The tool SHALL update each controller by sending the firmware image to that
device's authenticated OTA update endpoint, supplying the OTA password in the
`X-OTA-Password` request header. The tool SHALL read the OTA password from the
`OPENSONOS_OTA_PASSWORD` environment variable, and when that variable is unset
SHALL prompt for it interactively with the input hidden. The tool SHALL NOT
require the password to be passed as a command-line argument.

#### Scenario: Password taken from the environment

- **WHEN** `OPENSONOS_OTA_PASSWORD` is set in the environment
- **THEN** the tool uses its value as the `X-OTA-Password` header for every upload
- **AND** the tool does not prompt for the password

#### Scenario: Password prompted when absent

- **WHEN** `OPENSONOS_OTA_PASSWORD` is not set
- **THEN** the tool prompts the operator for the OTA password with input hidden
- **AND** uses the entered value for every upload

### Requirement: Tool Updates Controllers Sequentially With Verified Completion

The tool SHALL update the discovered controllers one at a time, never
concurrently. For each controller, after the upload completes the tool SHALL
tolerate the device dropping off the network as it reboots — a dropped
connection or reset immediately after a successful upload SHALL be treated as
expected, not as a failure. The tool SHALL then poll the device's `/status`
endpoint until the device responds again reporting the newly uploaded firmware
version, subject to a timeout. Between finishing one controller and beginning
the next, the tool SHALL wait at least 15 seconds as a settle floor.

#### Scenario: Device is verified back on the new version

- **WHEN** a controller has been sent new firmware and reboots
- **THEN** the tool tolerates the connection drop during reboot without erroring
- **AND** the tool polls `/status` until the device reports the new firmware version
- **AND** the tool waits at least 15 seconds before starting the next controller

#### Scenario: Updates never overlap

- **WHEN** the tool has more than one controller to update
- **THEN** it updates them strictly one at a time, beginning the next only after
  the current device is verified and the settle delay has elapsed

### Requirement: Tool Aborts the Run on a Failed Update

If a controller does not come back reporting the new firmware version within the
verification timeout, the tool SHALL stop the run immediately without updating
any further controllers, and SHALL report which controller failed and how many
controllers had already been updated successfully. The tool SHALL exit with a
non-zero status in this case.

#### Scenario: A device fails to return on the new version

- **WHEN** a controller does not report the new firmware version within the
  verification timeout after its update
- **THEN** the tool stops and does not update any remaining controllers
- **AND** the tool reports the failed controller and the count already updated
- **AND** the tool exits with a non-zero status

#### Scenario: A device already on the target version is skipped

- **WHEN** a discovered controller already reports the firmware version being
  rolled out
- **THEN** the tool may skip re-flashing that controller
- **AND** the tool reports it as already up to date

### Requirement: Tool Updates Only Controllers Matching the Firmware's Target Board

The tool SHALL determine the target board of the firmware image being rolled out
by reading a board identifier embedded in the image itself, so the image is
self-describing and no companion file is required. When the image carries a board
identifier, the tool SHALL flash only those discovered controllers whose reported
board identifier equals the image's target board. A controller whose board does
not match, and a controller that does not report a board at all, SHALL be
excluded from the set of controllers to update. Excluded controllers SHALL be
reported to the operator with the reason for exclusion — never silently dropped —
so the operator can see that a device was intentionally skipped rather than
missed.

The tool SHALL provide an explicit override flag (e.g. `--force`) that disables
board matching and updates every discovered controller regardless of board, for
the deliberate case where the operator accepts responsibility for a cross-board
flash.

When the firmware image carries no board identifier — a legacy image built before
board embedding — the tool SHALL fall back to its prior behavior of not filtering
by board, and SHALL warn the operator that board matching is unavailable for this
image. This fallback SHALL NOT make the tool less safe than a board-unaware
version: version-based selection and all confirmation, verification, and
abort-on-failure behavior continue to apply.

Board matching SHALL be applied when selecting which controllers to update, in
addition to (not instead of) skipping controllers already on the target firmware
version.

#### Scenario: Matching-board controllers are updated

- **WHEN** the firmware image declares a target board and one or more discovered
  controllers report the same board
- **THEN** those controllers are eligible for update (subject to version and
  confirmation)

#### Scenario: Mismatched-board controllers are excluded and reported

- **WHEN** a discovered controller reports a board different from the image's
  target board
- **THEN** the tool excludes it from the controllers to update
- **AND** reports it as skipped, stating that its board does not match the image

#### Scenario: Unknown-board controllers are excluded and reported

- **WHEN** a discovered controller does not report a board and the image declares
  a target board
- **THEN** the tool excludes it from the controllers to update
- **AND** reports it as skipped, stating that its board could not be determined

#### Scenario: Force overrides board matching

- **WHEN** the operator passes the override flag (e.g. `--force`)
- **THEN** the tool disables board matching
- **AND** every discovered controller is eligible for update regardless of board

#### Scenario: Legacy image without a board identifier falls back safely

- **WHEN** the firmware image carries no embedded board identifier
- **THEN** the tool does not filter controllers by board
- **AND** warns the operator that board matching is unavailable for this image
- **AND** continues to apply version selection, confirmation, verification, and
  abort-on-failure exactly as before

### Requirement: Upload Failures Are Reported As Failures

The tool SHALL distinguish a failed upload from the expected reboot. If it cannot
establish a connection to a controller (refused, no route, or unreachable), or the
upload does not complete within the upload timeout, the tool SHALL report the
upload as failed with the reason and SHALL NOT treat it as the device rebooting.
Only a dropped or reset connection after the whole image has been sent SHALL be
treated as the expected reboot. The upload timeout SHALL be long enough for an
image to cross a slow WiFi link.

#### Scenario: Controller cannot be reached

- **WHEN** the tool cannot connect to a controller to upload firmware
- **THEN** it reports the upload as failed and names the connection error
- **AND** it does not report the controller as updated or wait for a reboot

#### Scenario: Upload does not complete in time

- **WHEN** a controller accepts the connection but the upload does not finish within the upload timeout
- **THEN** the tool reports the upload as failed with a timeout reason

#### Scenario: Connection drops after the image is sent

- **WHEN** the connection drops or resets after the full image has been sent
- **THEN** the tool treats it as the expected reboot and proceeds to verify the new version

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

