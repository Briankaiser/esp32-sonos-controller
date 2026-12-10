## ADDED Requirements

### Requirement: Shifted Panel Scan-Out Recovers Without A Power Cycle

The board support package for an RGB-parallel panel SHALL restart the panel's display DMA periodically while the interface runs, so that a scan-out that has shifted relative to the panel frame returns to alignment within a few seconds without a power cycle. The restart SHALL NOT run on a task other than the interface task, and SHALL NOT produce a visible artefact when the scan-out is already aligned.

#### Scenario: A shifted scan-out recovers
- **WHEN** the panel scan-out is shifted after a software reboot
- **THEN** the picture returns to alignment within 10 seconds without a power cycle

#### Scenario: Aligned display is unaffected
- **WHEN** the scan-out is aligned
- **THEN** the periodic restart produces no visible flicker or tearing
