## 1. Implementation

- [x] 1.1 Set stack sizes: Sonos 8, Lyrics 6, Cmd 6, GENA 5, Web 6, WifiRoam 4, Diag 4 KB
- [x] 1.2 Delete the Arduino loop task at the end of `setup()`
- [x] 1.3 Both PlatformIO envs build; host tests pass
- [x] 1.4 `openspec validate --all --strict` is clean

## 2. Verification

- [ ] 2.1 Hardware: both devices on the new build exercise favorites, group/ungroup, volume, Settings, streaming and local playback; every task's `min_free` stays at least 1 KB
- [ ] 2.2 Compare the internal-RAM floor and dip counts with the rc.5 soak (308 B and 836 B)
