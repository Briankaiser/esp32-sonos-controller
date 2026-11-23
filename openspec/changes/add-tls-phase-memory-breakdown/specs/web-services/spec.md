## ADDED Requirements

### Requirement: Status Endpoint Reports Fetch Memory Cost By Phase

The `GET /status` response SHALL include `fetch_mem`: for each kind of
network fetch (`art_tls`, `art_plain`, `lyrics`), the number of fetches
started since boot and, for each phase of a fetch (`connect`, `first_read`,
`done`), an object reporting the drop in free internal RAM in bytes measured
from the start of that fetch: `max` (largest drop), `avg` (mean drop over the
fetches that reached the phase) and `big` (how many of those drops were at least
16 KB). A phase that has never been reached SHALL report `null` for `max` and
`avg` and `0` for `big`. For fetches that use TLS (`art_tls`, `lyrics`),
`fetch_mem` SHALL also report `connect_psram_avg` and `connect_psram_max`: the
mean and largest number of external-RAM allocations made by the TLS stack during
the connect phase, or `null` before any connect. Recording SHALL read counters only and
SHALL NOT cause any network traffic, allocate memory on the fetch's critical
path, or change fetch behavior.

#### Scenario: A TLS art fetch is recorded

- **WHEN** an album-art fetch over HTTPS runs
- **THEN** `fetch_mem.art_tls.count` increases by one
- **AND** each phase reports `max`, `avg` and `big` that include this fetch

#### Scenario: A kind that has not run yet

- **WHEN** no lyrics fetch has run since boot
- **THEN** `fetch_mem.lyrics.count` is `0`, each phase has `max` and `avg` of `null` and `big` of `0`, and `connect_psram_avg` and `connect_psram_max` are `null`

#### Scenario: A fetch that fails before data arrives

- **WHEN** a fetch fails after connecting but before reading data
- **THEN** the `connect` phase is recorded
- **AND** the later phases are left unchanged

#### Scenario: TLS memory placement is visible

- **WHEN** TLS connects have run
- **THEN** `connect_psram_avg` shows how many allocations per connect went to external RAM, so a connect that still takes large internal RAM can be told apart from one that does not
