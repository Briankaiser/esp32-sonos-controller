## Context

`tls_gate` is one mutex. Lyrics and TLS art take it; plain art takes nothing
(`Guard(engage=false)`), and the gate is released before the art decode, which runs
after `fetch_jpeg()` returns. Observed costs (device-wide upper bounds): lyrics
connect 14-24 KB and first read 22-27 KB; plain art first read 11-17 KB. Overlap of
those on an idle floor of ~65-75 KB is what reaches 1-4 KB.

## Decisions

- **Reuse the existing gate.** The same mutex now also covers plain art and the
  decode, held for the whole of `fetch_and_decode()`. Online-update work already takes
  it, and `env_idle()` already reads `in_use()`, so the update's "no art or lyrics
  fetch is active" rule becomes true for plain art too.
- **Headroom wait stays TLS-only.** `acquire()` gains a flag; plain art passes
  `false` so its behavior is unchanged except for ordering. Secure art keeps the 40 KB
  / 6 s admission.
- **Hold through decode.** Decode scratch memory and the pixel publish happen after the
  fetch; releasing earlier would let lyrics start mid-decode (the `art_decode+lyrics_tls`
  dips).
- **No priority between art and lyrics.** Whichever asks first goes first; the other waits
  (30 s bound). Art on a slow CDN can hold the gate for up to its 60 s deadline, in
  which case lyrics give up and retry on their back-off; that is acceptable for a
  best-effort feature.
- **Verification is by the existing diagnostics:** `heap_dips[].active` must no longer
  contain an art flag together with `lyrics_tls`.

## Risks

- A track change loads its second item up to a few seconds later. Lyrics are
  best-effort and art already tolerates delay.
- Art holds the gate during decode (~300 ms): negligible.
