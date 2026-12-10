## ADDED Requirements

### Requirement: Panel Starts From A Power-Cycled State On Every Boot

The board support package for a panel whose power is switchable SHALL power-cycle the panel at every boot, before the panel reset and initialisation sequence, so that a software reboot starts the panel in the same state as a cold power-on. The backlight SHALL remain off during the power cycle. The boot log SHALL record that the power cycle ran.

#### Scenario: Software reboot power-cycles the panel
- **WHEN** the device restarts through a software reset, such as after an online or LAN firmware install
- **THEN** the panel power is switched off, then on, before the panel reset pulse and initialisation

#### Scenario: Backlight stays off during the cycle
- **WHEN** the panel is being power-cycled at boot
- **THEN** the backlight remains off until the first frame is ready

#### Scenario: Power cycle is logged
- **WHEN** the panel power cycle completes at boot
- **THEN** one line recording it appears in the serial log
