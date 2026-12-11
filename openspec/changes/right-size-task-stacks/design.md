## Context

Measured peaks (high-water used) across a ~25 h soak on rc.5, both devices: Sonos 5.0 KB, Lyrics 3.9, Cmd 3.5 (0.8 earlier; rose on Kitchen after real use), GENA 3.1, Web 3.4, WifiRoam 1.3, Diag 1.7, UI 6.8, Art 6.9. Internal floors are 308-836 B.

## Decisions

- Size = peak + max(50%, 2 KB), rounded up to 1 KB: Sonos 8, Lyrics 6, Cmd 6, GENA 5, Web 6, WifiRoam 4, Diag 4. UI and Art stay at 12 KB (their margins are already near 5 KB).
- Delete the loop task with `vTaskDelete(nullptr)` at the end of `setup()`. `loop()` only yielded forever, so nothing is lost; the idle task reclaims the stack.
- Net saving about 30 KB internal RAM: Sonos 8, Lyrics 6, GENA 3, Web 2, WifiRoam 2, Cmd 2, loop 8, less 1 for Diag.
- Cmd is 6 KB, not the 3 KB first planned: the soak showed its peak rising with use.

## Risks

- A stack overflow reboots the device. The margin rule, the `/status` figures and heap_log's under-1-KB flag are the safeguards; each task's high-water mark must be re-read after the soak on the new build.
- Rarely-exercised paths (e.g. large favorites lists, big SOAP replies) may push a peak higher than the soak saw.
