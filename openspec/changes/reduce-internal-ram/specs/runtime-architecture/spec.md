## ADDED Requirements

### Requirement: Online Update Work Shares The Album Art Worker

Online-update work — the check schedule, the release check, the install and the confirmation of a newly installed image — SHALL run on the existing album-art worker task on core 0 and SHALL NOT hold a dedicated task or stack. It SHALL never run on the interface task. An album-art fetch requested while update work is running SHALL be served when that work finishes.

#### Scenario: No dedicated update task

- **WHEN** the device is running
- **THEN** there is no task dedicated to online updates

#### Scenario: Art request during an update check

- **WHEN** new album art is requested while a release check is in progress
- **THEN** the art is fetched after the check completes

#### Scenario: Image confirmation is unaffected

- **WHEN** a newly installed image has been running healthily for the required time
- **THEN** it is confirmed within a few seconds whether or not Online Updates is on
