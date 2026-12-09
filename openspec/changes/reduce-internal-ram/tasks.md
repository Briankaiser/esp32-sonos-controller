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
- [ ] 3.4 Hardware: `/status` shows `task_stacks`; no `Update` task; internal free RAM about 12 KB higher than before
- [ ] 3.5 Hardware: a new image still confirms about a minute after boot; an online update still installs; art still loads
- [ ] 3.6 Hardware: art worker `min_free` stays comfortably above zero after an online install
