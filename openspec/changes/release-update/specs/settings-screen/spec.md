## ADDED Requirements

### Requirement: Settings Screen Provides An Online Updates Control

The settings screen SHALL present an Online Updates on/off control and an Update Channel control (`Production` / `Prerelease`). Each SHALL reflect its persisted value when the screen is shown, and changing it SHALL persist the value and take effect without a restart. The Online Updates control SHALL default to off. The controls SHALL be reachable by the rotary encoder and touch like the other entries and SHALL be positioned within the safe area on round displays.

#### Scenario: Controls reflect persisted state

- **WHEN** the settings screen is opened
- **THEN** Online Updates shows the stored on/off state and Update Channel shows the stored channel

#### Scenario: Toggling takes effect immediately

- **WHEN** the user turns Online Updates on
- **THEN** the persisted value changes and the device schedules its first check per the normal schedule, without a restart

#### Scenario: Channel change persists

- **WHEN** the user changes Update Channel
- **THEN** the persisted channel changes and the next check uses it

### Requirement: Settings Screen Shows The Running Firmware Version

The settings screen SHALL show the running firmware version string as a read-only entry, read from the value built into the firmware with no network request, so a user can tell whether an update has been applied.

#### Scenario: Version is shown

- **WHEN** the settings screen is opened
- **THEN** the running firmware version is displayed and matches the version reported by `/status`
