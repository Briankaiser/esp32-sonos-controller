# Hardware Abstraction Specification

## Purpose

Isolates every board-specific display, touch, and rotary-input detail behind a single per-board display profile, so that supporting a panel of a different resolution, physical size, or shape means adding a board support package and a build environment rather than editing any screen.
## Requirements
### Requirement: Single Board Selected Per Firmware Image

Each firmware image SHALL be built for exactly one board. The build SHALL select exactly one board support package, and SHALL fail with a diagnostic naming the available board identifiers when zero or more than one is selected.

#### Scenario: Building the round board environment

- **WHEN** the `crowpanel_21_round` environment is built
- **THEN** the build succeeds
- **AND** only that board's support package is compiled into the image
- **AND** the image reports a 480x480 display of round shape

#### Scenario: Building the rectangular reference environment

- **WHEN** the `ref_rect_stub` environment is built
- **THEN** the build succeeds
- **AND** the image reports an 800x480 display of rectangular shape
- **AND** the image reports that no rotary encoder is present

#### Scenario: No board selected

- **WHEN** a build is invoked without selecting a board support package
- **THEN** compilation fails
- **AND** the diagnostic names the available board identifiers

### Requirement: Display Profile Is The Sole Hardware Contract For UI Code

Each board support package SHALL expose exactly one display profile declaring pixel dimensions, physical size, pixel density, panel shape, and which input devices are present. Code that composes screens SHALL depend only on that profile, and SHALL NOT branch on a board identifier.

#### Scenario: Screen composition reads geometry from the profile

- **WHEN** a screen is composed
- **THEN** every element's position and size derives from the active display profile
- **AND** no board identifier appears in the composition path

#### Scenario: Adding a board does not touch screen code

- **WHEN** a new board support package declares an existing layout archetype at a resolution not previously supported
- **THEN** every screen compiles and composes for the new profile
- **AND** no file that composes screens is modified

### Requirement: Panel Shape Defines A Safe Area

The display profile SHALL declare a safe area that excludes any region the panel does not physically render. For a round panel, the safe area SHALL be the inscribed disc. For a rectangular panel, the safe area SHALL be the full extent less any declared margin.

#### Scenario: Round panel excludes framebuffer corners

- **WHEN** the active profile declares a round shape
- **THEN** the declared safe area excludes the four corners of the framebuffer

#### Scenario: Rectangular panel uses full extent

- **WHEN** the active profile declares a rectangular shape
- **THEN** the declared safe area equals the panel extent less the profile's declared margin

### Requirement: Absent Input Devices Degrade Gracefully

The display profile SHALL declare whether a rotary encoder and a touch digitizer are present. Every control action reachable on a board with an encoder SHALL remain reachable on a board without one.

#### Scenario: Volume adjustment on a board with an encoder

- **WHEN** the active profile declares an encoder is present
- **AND** the user rotates the encoder
- **THEN** a volume-change intent is raised carrying the rotation delta

#### Scenario: Volume adjustment on a board without an encoder

- **WHEN** the active profile declares no encoder is present
- **THEN** an on-screen volume control is presented instead
- **AND** adjusting it raises the same volume-change intent that an encoder would raise

#### Scenario: No dead code for absent devices

- **WHEN** a firmware image is built for a board declaring no encoder
- **THEN** the image contains no encoder-handling code path

### Requirement: Display Recovers From A Flash-Write Scan-Out Shift

The board support package SHALL provide an operation that rebuilds the panel's RGB output and repaints the screen. The firmware SHALL run it on the interface task in each of these cases, so that a scan-out left shifted by a flash write returns to alignment without a reboot or power cycle:

- after a firmware-image confirmation write;
- after a runtime write of a stored setting, once the settings screen (including its pickers) and the favorites screen are closed;
- after a firmware write that ends without a reboot, such as a failed or aborted update;
- each time the display wakes from idle, before the backlight turns on.

A rebuild requested by a stored-setting write SHALL NOT run while the settings screen, one of its pickers, or the favorites screen is open; it SHALL run once when the last of them closes. Rebuild requests raised close together SHALL be coalesced into a single rebuild. Every rebuild SHALL be logged with the trigger that caused it. On a board with no real scan-out the operation SHALL be a no-op. The rebuild changes no on-screen content or layout, so the round-display safe-area obligations of the repainted screen are unchanged.

#### Scenario: Confirm write is followed by a display rebuild
- **WHEN** the running image is confirmed and flash is written
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen once

#### Scenario: Setting changed on the settings screen does not blank the screen
- **WHEN** a stored setting is written (for example a lyrics, update or group-volume change) while the settings screen or one of its pickers is open
- **THEN** the screen is not rebuilt and does not blank while the screen stays open

#### Scenario: Closing the settings screen rebuilds once
- **WHEN** one or more stored settings were written while the settings screen was open and it is then closed
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen once

#### Scenario: Closing the favorites screen rebuilds if a setting was written
- **WHEN** a stored setting was written while the favorites screen was open and it is then closed
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen once

#### Scenario: No settings written, no rebuild on close
- **WHEN** the settings or favorites screen is opened and closed without any stored setting being written
- **THEN** no rebuild runs

#### Scenario: Settings write is followed by a display rebuild
- **WHEN** a stored setting is written while neither the settings screen nor the favorites screen is open (for example a home room chosen over the web)
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen

#### Scenario: Firmware write that does not reboot is followed by a display rebuild
- **WHEN** a LAN or online firmware update writes flash and then fails or is aborted without rebooting
- **THEN** the interface task rebuilds the panel's RGB output and repaints the full screen

#### Scenario: Wake from idle rebuilds before the backlight turns on
- **WHEN** the display wakes from idle, by a touch or by playback resuming
- **THEN** the panel's RGB output is rebuilt and the screen repainted before the backlight turns on, so the rebuild's blank interval is not visible

#### Scenario: Shift that occurred while idle is gone on wake
- **WHEN** a flash write, such as an online update installing while the screen is dark, has left the picture shifted during idle
- **THEN** the picture is aligned when the display wakes, with no power cycle

#### Scenario: Shifted display recovers
- **WHEN** a flash write has left the picture shifted (white band, edge flicker) while the screen is on
- **THEN** the picture is aligned again after the rebuild, with no power cycle

#### Scenario: Burst of writes yields one rebuild
- **WHEN** several rebuild requests are raised before the interface task next checks for them
- **THEN** exactly one rebuild runs

#### Scenario: Rebuild is logged with its trigger
- **WHEN** any rebuild runs
- **THEN** the serial log records the rebuild, its trigger (confirm, settings write, firmware write, or wake) and whether it succeeded

#### Scenario: Reference stub is unaffected
- **WHEN** the rectangular reference board runs the same code
- **THEN** the rebuild operation does nothing

