## Context

A signed manifest carries `sha256` of the release `.bin`. The installer already
checks the download against it, so an installed image equals its release by
construction on the online and signed LAN paths. Nothing lets an operator see that
afterwards, and the bare-image path has no digest check at all.

## Decisions

- **Source of truth:** the bytes in the running app partition, not a value
  remembered at install time, so it also describes a bare-image install or a
  rollback. The image length is found by walking the app image header (segments,
  checksum byte, appended 32-byte digest) and exactly those bytes are hashed. That
  equals the SHA-256 of the installed `.bin`, i.e. the manifest's `sha256`. The IDF's
  `esp_partition_get_sha256` was tried first and rejected: it stops before the
  appended digest, so it matches neither the file nor the manifest (found on
  hardware, 2026-12-09). The header walk is pure code with host tests; it refuses
  anything that is not a well-formed image that fits the slot.
- **When:** once, on the art worker's background hook, the first time it runs. It
  reads the slot in 4 KB chunks, yielding between chunks, and takes about a second; it never runs on the interface task and never holds a lock other tasks
  want. Cached in a static 65-byte buffer; `/status` only reads it.
- **Before it is ready:** the field is `null` rather than absent, so a poller can
  tell "not yet" from "old firmware that predates the field".
- **Failure:** if the IDF returns an error the field stays `null` and one line is
  logged; nothing else depends on it.

## Risks

- Reading 1.9 MB of flash could disturb the RGB panel the way flash writes can.
  Mitigated by chunked reads that yield, and by checking the display during the
  first computation on hardware.
