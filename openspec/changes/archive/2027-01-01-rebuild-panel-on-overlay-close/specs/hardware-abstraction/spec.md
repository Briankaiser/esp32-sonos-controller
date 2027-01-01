## MODIFIED Requirements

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
