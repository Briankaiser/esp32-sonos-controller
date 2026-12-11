## Why

Task stacks live in internal RAM, which is the scarce resource: since the art/lyrics gate shipped, the internal-RAM floor still dropped to 308 B (Kitchen) and 836 B (Bathroom) during art fetches, with no allocation failures yet. The stacks are far larger than measured use (Sonos 5.0 of 16 KB, Lyrics 3.9 of 12 KB, GENA 3.1 of 8 KB, Web 3.4 of 8 KB, WifiRoam 1.3 of 6 KB), and the Arduino loop task holds 8 KB while idle. Right-sizing them frees about 30 KB of internal RAM, an order of magnitude more than any other remaining lever.

## What Changes

- Task stacks are sized from measured peak use: peak plus at least 50% and at least 2 KB. New sizes: Sonos 16→8 KB, Lyrics 12→6 KB, GENA 8→5 KB, Web 8→6 KB, WifiRoam 6→4 KB, Cmd 8→6 KB, Diag 3→4 KB (it has only 1.3 KB free). UI and Art are unchanged (used 6.8 and 6.9 of 12 KB).
- The idle Arduino loop task is deleted at the end of setup, returning its 8 KB stack.
- No behavior change; `task_stacks` in `/status` keeps reporting each task so the margins stay visible.

## Capabilities

### New Capabilities

### Modified Capabilities
- `runtime-architecture`: task stacks are sized from measured use with a stated margin, and the idle loop task holds no stack.

## Impact

- `src/main.cpp`, `src/app/lyrics/service.cpp`, `src/app/sonos/eventing.cpp`, `src/services/wifi_roam.cpp`, `src/services/diag.cpp`; `CHANGELOG.md` is not needed (no user-visible change).
- Risk: an undersized stack overflows and reboots the device. Mitigated by the 2 KB / 50% margin, the `/status` `min_free` figure, and heap_log's flag for any stack under 1 KB free.
