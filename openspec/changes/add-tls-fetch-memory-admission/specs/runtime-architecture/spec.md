## ADDED Requirements

### Requirement: Secure Fetches Wait For Internal Memory Headroom

Before starting a secure (TLS) album-art or lyrics fetch, the device SHALL wait, for a bounded time, until internal RAM free space is above a headroom threshold. If headroom does not return within the bound, the device SHALL give up for that attempt using the fetch's normal failure handling, without affecting playback or the rest of the interface. When internal RAM is already above the threshold, the fetch SHALL start without added delay.

#### Scenario: Plenty of internal RAM

- **WHEN** a secure fetch is requested and internal RAM free space is above the headroom threshold
- **THEN** the fetch starts immediately

#### Scenario: Internal RAM temporarily low

- **WHEN** a secure fetch is requested while internal RAM free space is below the headroom threshold
- **AND** free space rises above the threshold within the bounded wait
- **THEN** the fetch starts once headroom is available

#### Scenario: Internal RAM stays low

- **WHEN** internal RAM free space stays below the headroom threshold for the whole bounded wait
- **THEN** the fetch is given up for that attempt
- **AND** lyrics retry after their normal back-off, and album art keeps the current image
- **AND** playback control and the interface remain responsive
