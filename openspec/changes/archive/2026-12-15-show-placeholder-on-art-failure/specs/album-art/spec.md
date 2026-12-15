## MODIFIED Requirements

### Requirement: Device Fetches and Displays Album Art for the Current Track

When a track's album art URL is available, the device SHALL fetch the JPEG from that URL, decode it, and display it in the album art area of the now-playing screen. When no art URL is available or the fetch fails, the device SHALL display a placeholder and SHALL NOT keep showing the art of a previous track. The device SHALL not re-fetch art whose URL matches the art already displayed.

#### Scenario: New track with art URL

- **WHEN** the polled track has an album art URL that differs from the last displayed URL
- **THEN** the device fetches the JPEG from that URL on a background task
- **AND** the decoded image appears in the album art area of the now-playing screen

#### Scenario: Art fetch fails

- **WHEN** the art fetch returns an HTTP error, times out, or is given up
- **THEN** the album art area shows the placeholder, not the previously displayed art
- **AND** the device does not crash or reboot

#### Scenario: New track has no art URL

- **WHEN** the polled track has no album art URL while art from an earlier track is displayed
- **THEN** the album art area shows the placeholder

#### Scenario: Same track polled again

- **WHEN** consecutive polls return the same album art URL
- **THEN** no new fetch is issued
- **AND** the displayed art remains unchanged

### Requirement: Non-Image Art Responses Are Rejected Without Decoding

The device SHALL NOT pass a non-image response body to the JPEG decoder, and
SHALL NOT pass a JPEG the decoder cannot render correctly. If the art request
returns a non-2xx HTTP status, returns a body that is not a JPEG image, or
returns a progressive JPEG, the device SHALL discard the response and show the
placeholder rather than the previously displayed art. The device SHALL NOT crash, reboot, or render
corrupted output as a result.

#### Scenario: Art URL returns an HTTP error

- **WHEN** the art request receives a non-2xx HTTP status (e.g. 404 for missing
  or expired art)
- **THEN** the device does not attempt to decode the response body
- **AND** the album art area shows the placeholder

#### Scenario: Response body is not a JPEG

- **WHEN** the art request returns a 2xx response whose body is not a JPEG image
- **THEN** the device rejects it without decoding
- **AND** the device does not crash or render corrupted pixels
- **AND** the album art area shows the placeholder

#### Scenario: Art is a progressive JPEG

- **WHEN** the art request returns a 2xx response whose body is a progressive
  JPEG (for example Sonos Radio station art)
- **THEN** the device rejects it without decoding
- **AND** the placeholder is shown instead of streaked or partial pixels
