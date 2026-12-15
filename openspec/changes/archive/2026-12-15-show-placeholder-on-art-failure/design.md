## Decisions

- **One place decides.** `fetch_and_decode()` now returns whether new art was published. The art task calls
  `art::clear()` for any `false`, so every failure path (gate busy, HTTP error, empty body, not a JPEG,
  open/decode failure) behaves the same, including ones added later.
- **`art::clear()`** drops the pixel pointer and URI, restores the default accent and bumps the version, so
  the UI's existing version check applies it. It is a no-op when nothing is displayed, so a URL that keeps
  failing does not churn the screen.
- **No art URL.** The sonos poll and the GENA handler previously nudged the art task only for a non-empty,
  changed URI, so a track with no art never reached it. The poller now also nudges when the URI is empty
  but art is displayed; the art task clears it.
- **Retry is unchanged.** After a clear the displayed URI is empty, so the next poll nudges again, exactly as
  it did while the old (stale) URI stayed in place; a failing URL is retried at the poll rate as before.
- **Old art stays while a new fetch is in flight.** It is replaced on success or removed on failure;
  hiding it at the start of every fetch would blank the art on every track change.

## Risks

- A momentary empty art URI in the polled metadata (for example around a stop) now blanks the art until
  the next non-empty URI, which triggers a normal fetch. Cheap and self-healing.
- A transient failure (for example the fetch gate busy for 30 s) blanks art that a retry restores a few
  seconds later. Accepted: a blank placeholder is better than a wrong picture.
