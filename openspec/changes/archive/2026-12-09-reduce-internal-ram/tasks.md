## 1. Stack reporting

- [x] 1.1 Add `task_stacks` (registry + JSON fragment) and register every firmware task where it is created
- [x] 1.2 Report `task_stacks` on `/status`

## 2. Update work on the art worker

- [x] 2.1 Turn the update task loop into `release::update_tick()` and remove the dedicated task
- [x] 2.2 Art worker wakes at least once a second and calls a background hook; `main.cpp` wires the hook
- [x] 2.3 `CHANGELOG.md`: not user-visible, no entry

## 3. Verification

- [x] 3.1 Both PlatformIO envs build (`crowpanel_21_round`, `ref_rect_stub`)
- [x] 3.2 `pio test -e test_native` passes
- [x] 3.3 `openspec validate --all --strict` is clean
- [x] 3.4 Hardware: `/status` shows `task_stacks`; no `Update` task; internal free RAM about 12 KB higher than before (2026-12-09: nine tasks listed on both controllers, none for updates; about 15 KB more internal free measured when the task was removed)
- [x] 3.5 Hardware: a new image still confirms about a minute after boot; an online update still installs; art still loads (2026-12-09: eight online installs and several LAN installs, each confirmed within about 70 s of boot; art and lyrics kept loading)
- [x] 3.6 Hardware: art worker `min_free` stays comfortably above zero after an online install (2026-12-09: 5.4 KB free of 12 KB through a live-polled online install and the checks around it; it was 1.3 KB before the manifest buffer moved to the heap)
