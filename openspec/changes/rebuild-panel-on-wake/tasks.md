## 1. Rebuild request

- [x] 1.1 Add a `display_recovery` module with `Reason {None, Confirm, Settings, FirmwareWrite, Wake}`, an atomic `request(Reason)` safe from any task, and `take()` for the UI task only
- [x] 1.2 Replace `health::take_flash_write_event()` and its bool with `display_recovery::request(Reason::Confirm)` after the confirm write
- [x] 1.3 Change `bsp::rebuild_display()` to return `bool` and drop its own log line; the reference stub returns true and does nothing
- [x] 1.4 Native unit tests for `display_recovery`: a single request is taken once, a burst coalesces to one take, and `take()` resets to None

## 2. Triggers

- [x] 2.1 UI loop: take a request and rebuild, logging `[Display] rebuilt (<reason>): ok|FAILED`; discard any request raised before `display_init()`; leave a request pending while the screen is idle (the wake rebuild consumes it) and while a firmware write is active
- [x] 2.2 Raise `Reason::Settings` from every `prefs.cpp` setter after the write commits
- [x] 2.3 Raise `Reason::FirmwareWrite` when the updating-firmware state ends without a reboot (`ota::set_active(false)` after it was active), which covers LAN failure or abort and online abort in one place
- [x] 2.4 Touch wake (`now_playing_wake_from_touch`) and playback-resume wake (`now_playing_update`): clear any pending request, rebuild, `lv_refr_now()`, then turn the backlight on, logging reason `wake`. Put this in one shared wake helper so the two paths cannot drift

## 3. Docs

- [x] 3.1 Add a `CHANGELOG.md` entry under `## [Unreleased]`: the display no longer stays misaligned after waking from idle or after a settings change or failed update
- [x] 3.2 Update the display scan-out notes in `docs/` (if present) to list the new triggers — none exist, so nothing to update

## 4. Verification

- [x] 4.1 `pio run -e crowpanel_21_round` and `pio run -e ref_rect_stub` both build
- [x] 4.2 `pio test -e test_native` passes
- [x] 4.3 `openspec validate --all --strict` is clean
- [ ] 4.4 Hardware: wake from idle by touch and by starting playback; the backlight comes on over a finished frame with no visible blank, and the log shows `rebuilt (wake): ok` each time
- [ ] 4.5 Hardware: reproduce the Kitchen case. On the bench build (`crowpanel_21_round_bench` with `scripts/mock_release_server.py`), let an online update install while the screen is idle, then wake; the picture is aligned
- [ ] 4.6 Hardware: change a setting while the screen is on; the log shows `rebuilt (settings): ok` and the screen is aligned. Attach a `/screenshot` capture after wake
- [ ] 4.7 Soak on Kitchen and Bathroom with online updates on, watching free heap and the largest free block across repeated wakes
