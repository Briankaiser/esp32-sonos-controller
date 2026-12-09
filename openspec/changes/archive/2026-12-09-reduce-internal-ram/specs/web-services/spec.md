## ADDED Requirements

### Requirement: Status Endpoint Reports Task Stack Headroom

`GET /status` SHALL report a `task_stacks` object with one entry per firmware task, keyed by task name, giving the task's stack size in bytes (`size`) and the smallest amount of free stack observed since boot in bytes (`min_free`). The values SHALL be read from the device's own memory with no network or speaker queries.

#### Scenario: Stack headroom is reported for each task

- **WHEN** a client requests `/status` on a running device
- **THEN** the response contains `task_stacks` with an entry for each firmware task
- **AND** each entry reports `size` and `min_free` in bytes, with `min_free` no larger than `size`
