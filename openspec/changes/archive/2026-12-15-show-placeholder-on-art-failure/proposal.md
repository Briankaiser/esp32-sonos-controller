## Why

When an album-art fetch fails, or the new track has no art, the now-playing screen keeps showing the
previous track's art. That is wrong information (the picture belongs to a song that is no longer playing),
and it contradicts the requirement's own first sentence, which says a failed or missing art shows the
placeholder. The scenarios and the code settled on "keep the old art".

## What Changes

- If a track's album art cannot be shown for any reason (the fetch fails or gives up, the response is
  not a usable JPEG, the decode fails) the album art area shows the placeholder, not the previous art.
- A track change to a track with no art URL also shows the placeholder.
- The accent colour returns to the default when art is cleared.
- Successful art is unchanged. Failed fetches are still retried by the existing per-poll mechanism.
- No change to what is fetched, no new network traffic.

## Capabilities

### New Capabilities

### Modified Capabilities
- `album-art`: failure and missing art show the placeholder instead of the last art.

## Impact

- `src/app/sonos/art.cpp/.h` (`art::clear()`, task clears on failure or empty URI),
  `src/main.cpp` (notify the art task when art must be cleared),
  `src/ui/screens/now_playing.cpp` (hide the image and reset the accent when cleared).
- Visible on the screen when art fails; `CHANGELOG.md` entry under `### Changed`.
