## ADDED Requirements

### Requirement: Display Recovers From A Flash-Write Scan-Out Shift

The board support package SHALL provide an operation that rebuilds the panel's RGB output and repaints the screen, and the firmware SHALL run it on the interface task after a firmware-image confirmation write, so that a scan-out left shifted by the flash write returns to alignment without a reboot or power cycle. On a board with no real scan-out the operation SHALL be a no-op.

#### Scenario: Confirm write is followed by a display rebuild
- **WHEN** the running image is confirmed and flash is written
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen once

#### Scenario: Shifted display recovers
- **WHEN** the confirm write has left the picture shifted (white band, edge flicker)
- **THEN** the picture is aligned again after the rebuild, with no power cycle

#### Scenario: Reference stub is unaffected
- **WHEN** the rectangular reference board runs the same code
- **THEN** the rebuild operation does nothing
