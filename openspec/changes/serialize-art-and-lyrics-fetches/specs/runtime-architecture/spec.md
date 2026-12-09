## ADDED Requirements

### Requirement: Album Art And Lyrics Work Does Not Overlap

The device SHALL NOT run a lyrics fetch at the same time as an album-art fetch or an album-art decode, whether the art is fetched over HTTP or HTTPS. The art decode counts as part of the art work. A fetch that cannot start because the other kind is in progress SHALL wait for it, up to a bounded time, and SHALL then give up for that attempt without affecting playback or the rest of the interface, with the same failure handling as for secure fetches. A plain-HTTP art fetch SHALL take its turn but SHALL NOT wait for internal-RAM headroom; that admission applies to secure fetches only.

#### Scenario: Track change with plain-HTTP art

- **WHEN** a track change requires an album-art fetch over HTTP and a lyrics fetch
- **THEN** the art fetch and decode and the lyrics fetch run one after the other, not concurrently
- **AND** both complete if each finishes within the bounded wait

#### Scenario: Lyrics requested during art decode

- **WHEN** a lyrics fetch is requested while an album-art decode is running
- **THEN** the lyrics fetch starts only after the decode has finished

#### Scenario: Art requested during a lyrics fetch

- **WHEN** an album-art fetch is requested while a lyrics fetch is running
- **THEN** the art fetch starts only after the lyrics fetch has finished
- **AND** if the lyrics fetch outlasts the bounded wait, the art fetch gives up for that attempt and the placeholder is shown

#### Scenario: Plain art when internal RAM is low

- **WHEN** a plain-HTTP art fetch is requested while no other fetch is running and internal RAM free space is below the secure-fetch headroom threshold
- **THEN** the art fetch starts without waiting for headroom
