## 1. Implementation

- [x] 1.1 `bsp::rebuild_display()` on the round board (delete RGB panel, `begin()`, repaint); no-op on the stub
- [x] 1.2 `health` raises a flash-write event after the confirm; the interface loop polls it and rebuilds
- [x] 1.3 Remove the boot-time LCD power cycle and the periodic DMA restart
- [x] 1.4 Both PlatformIO envs build; host tests pass
- [x] 1.5 CHANGELOG `[Unreleased]` entry

## 2. Diagnosis (test-only tooling, never released)

- [x] 2.1 `crowpanel_21_round_displaydebug` env with `GET /debug/display?op=reinit|hwreset|powercycle|rebegin`, refused by `release.py`
- [x] 2.2 On a live bad display: panel-side ops and DMA restart fail; `rebegin` clears it

## 3. Verification

- [x] 3.1 `openspec validate --all --strict` is clean
- [x] 3.2 Hardware (Bathroom, serial attached): 6 consecutive rc.5 boots, each rebuilt ("ok") and clean; expected & observed: any flip near 60 s recovers on its own within a few seconds, and the blank is brief
