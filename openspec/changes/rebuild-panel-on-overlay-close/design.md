## Context

The interface task takes a pending rebuild request every frame unless the screen is idle or a firmware write is active (`main.cpp`). Every `prefs.cpp` setter raises a `kSettings` request, so a settings toggle blanks the screen about 0.5 s later while the user is still on the settings screen. `now_playing_update` already decides whether a modal covers the screen by checking for a visible child of `lv_layer_top()`; the settings screen, room picker, group overlay and favorites screen are all such children.

## Decisions

- **Hold, don't drop.** While a modal is visible, a pending `kSettings` request stays pending; when no modal is visible the existing take-and-rebuild runs once. A burst of writes in one settings visit is already coalesced into a single request by `display_recovery`.
- **Reuse the "covered" check.** Expose it as `screens::now_playing_modal_open()` (UI task) rather than tracking open/close events in each screen. It covers the settings screen, its room picker and group overlay, and the favorites screen without touching them, and it cannot get out of step with what is actually on screen.
- **Peek before taking.** Add `display_recovery::peek()` so the loop can leave a `kSettings` request in place while a modal is open, but still take any other reason. Rejected: gating all reasons on the modal, because a firmware-write recovery should not wait on the user.
- **Only the settings trigger waits.** Wake already rebuilds before the backlight and is synchronous. Confirm and firmware-write requests are rare and not caused by the user's taps.
- **Writes outside the screens are unchanged.** A web-initiated write rebuilds right away. Waiting for a screen that may never open would leave the request pending indefinitely; the wake rebuild would still catch it, but the existing behavior is simpler and was soaked.
- **The rebuild after close is still visible.** It happens on the now-playing screen about one frame after the overlay is removed, a short blank on a screen the user has just returned to. It is one blank per visit instead of one per change. Deferring further, to the next wake, is possible but leaves a shifted screen on until then.

## Risks / Trade-offs

- [A shift caused by a settings write is shown until the screens close] → No shift has ever been seen from a settings write; closing the screen rebuilds, and wake rebuilds.
- [A modal that never closes, such as one left open] → The settings screens already close on touch outside and on idle; the wake rebuild still applies once the screen has gone dark.
- [`peek` and `take` race with a request raised between them] → A request raised in between is either seen on the next frame or overwritten by a later one; both coalesce, as today.

## Migration Plan

Ship in the next prerelease and check on hardware that toggling several settings does not blank the screen until the screen is closed, and that one rebuild line appears per visit. Rollback is the normal signed release path.
