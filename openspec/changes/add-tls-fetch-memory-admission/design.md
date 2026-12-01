## Context

Internal RAM is the scarce resource: idle free is 61–75 KB, and a TLS fetch
plus a speaker event burst can briefly push it to near zero. mbedTLS memory is
in PSRAM, so what remains is lwIP/socket buffers, the WiFi stack and concurrent
tasks. Measured per-fetch cost (device-wide, upper bound) averages 3–7 KB at
connect with rare 16–35 KB spikes. Dips need an overlap of several consumers.

## Decisions

- **Where:** inside `tls_gate`, after the mutex is acquired and before the
  caller proceeds. One place covers both art and lyrics and cannot be skipped by
  a new caller. The mutex is held while waiting, so fetches stay serialized and
  a waiting fetch does not race a second one.
- **Threshold:** 40 KB of internal free RAM (`heap_caps_get_free_size`,
  `MALLOC_CAP_INTERNAL`). Idle free is 61 KB or more, so an idle device passes
  immediately; the worst observed floors are under 2 KB, so any overlap that
  gets near them is deferred. Constants in `tls_gate.cpp`, not user-configurable.
- **Wait policy:** poll every 250 ms for up to 6 s, then give up for that
  attempt. The total with the existing gate wait stays bounded; neither the
  interface task nor playback ever blocks (fetches already run on core 0).
- **Give-up behavior:** `Guard::ok()` returns false, exactly as for a gate
  timeout. Lyrics treat it as a transient miss (20 s backoff, then retry).
  Art keeps its current behavior for a failed gate.
- **Scope:** TLS fetches only (the gate is not engaged for plain HTTP). Plain-
  HTTP art also costs 13–15 KB at first read and is a candidate for the same
  check; left out until the TLS result is measured.
- **Observability:** two counters in `diag` (waited, gave up) served on
  `/status` and logged nightly. Static storage, updated under the existing diag
  critical-section pattern, no allocation.

## Risks

- A persistently low heap would make lyrics and art TLS fetches never start.
  That is the intended outcome in that state (and they would likely have failed
  or hurt playback), but the give-up counter makes it visible.
- Waiting delays a fetch by up to 6 s when memory is tight; lyrics are
  best-effort and art already tolerates a short delay.
- The threshold is a judgement from one fleet's data; if idle free RAM falls
  below 40 KB on some board the check would block every fetch. Mitigation: the
  counters, and the threshold being one constant.
