## Context

A signed manifest carries `sha256` of the release `.bin`. The installer already
checks the download against it, so an installed image equals its release by
construction on the online and signed LAN paths. Nothing lets an operator see that
afterwards, and the bare-image path has no digest check at all.

## Decisions

- **Source of truth:** the SHA-256 of the running app partition as the IDF reports
  it (`esp_partition_get_sha256` on the running partition), not a value remembered
  at install time. It describes what is actually in flash, including after a
  rollback or a bare-image install. Verified on hardware against the release
  manifest digest before the task is closed; if the IDF's image length ever
  differs from the `.bin` length the field would be misleading, so that check is
  part of the verification, not an assumption.
- **When:** once, on the art worker's background hook, the first time it runs. It
  reads flash through the memory-mapped path and takes a few hundred milliseconds
  at most; it never runs on the interface task and never holds a lock other tasks
  want. Cached in a static 65-byte buffer; `/status` only reads it.
- **Before it is ready:** the field is `null` rather than absent, so a poller can
  tell "not yet" from "old firmware that predates the field".
- **Failure:** if the IDF returns an error the field stays `null` and one line is
  logged; nothing else depends on it.

## Risks

- Reading 1.9 MB of flash could disturb the RGB panel the way flash writes can.
  Mitigated by using the mapped read path and checking the display during the
  first computation on hardware.
