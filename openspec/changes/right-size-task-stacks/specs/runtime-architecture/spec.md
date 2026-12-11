## ADDED Requirements

### Requirement: Task Stacks Are Sized From Measured Use

Each firmware task's stack SHALL be sized to its measured peak use plus a margin of at least 50% and at least 2 KB, rather than a round number chosen in advance. The Arduino loop task, which does no work after startup, SHALL be deleted at the end of setup so that it holds no stack. The `task_stacks` figures reported by `/status` SHALL remain the measure used to check these margins.

#### Scenario: Margin is kept after right-sizing
- **WHEN** a device has run its normal workloads on a build with right-sized stacks
- **THEN** every task's `min_free` in `/status` is at least 1 KB

#### Scenario: Idle loop task holds no stack
- **WHEN** startup completes
- **THEN** the Arduino loop task no longer exists and its stack has been returned to the heap
