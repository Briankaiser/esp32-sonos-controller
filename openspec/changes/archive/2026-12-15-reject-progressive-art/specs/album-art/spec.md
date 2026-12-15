## MODIFIED Requirements

### Requirement: Non-Image Art Responses Are Rejected Without Decoding

The device SHALL NOT pass a non-image response body to the JPEG decoder, and
SHALL NOT pass a JPEG the decoder cannot render correctly. If the art request
returns a non-2xx HTTP status, returns a body that is not a JPEG image, or
returns a progressive JPEG, the device SHALL discard the response and show the
placeholder (or leave the previously displayed art for a transient failure as
specified elsewhere). The device SHALL NOT crash, reboot, or render corrupted
output as a result.

#### Scenario: Art URL returns an HTTP error

- **WHEN** the art request receives a non-2xx HTTP status (e.g. 404 for missing
  or expired art)
- **THEN** the device does not attempt to decode the response body
- **AND** the previously displayed art or the placeholder remains

#### Scenario: Response body is not a JPEG

- **WHEN** the art request returns a 2xx response whose body is not a JPEG image
- **THEN** the device rejects it without decoding
- **AND** the device does not crash or render corrupted pixels

#### Scenario: Art is a progressive JPEG

- **WHEN** the art request returns a 2xx response whose body is a progressive
  JPEG (for example Sonos Radio station art)
- **THEN** the device rejects it without decoding
- **AND** the placeholder is shown instead of streaked or partial pixels
