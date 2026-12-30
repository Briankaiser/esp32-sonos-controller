## Context

`bsp::rebuild_display()` deletes the RGB panel, calls `begin()` again and invalidates the screen. Today `health::tick()` sets one bool after the confirm write, and the UI loop (`main.cpp`) takes it and rebuilds. The archived design (`2026-12-10-recover-panel-scanout-shift`) records what failed on hardware: panel reinit, hardware reset, power cycle, and DMA restart. Only a rebuild clears the shift. Idle only sets the backlight to 0 (`now_playing.cpp`). Scan-out keeps running while the screen is dark, so a shift that happens while idle survives until wake. An online update installs only while input is idle (`env_idle`), which is when the backlight is most likely off.

The exact flash operation that shifted Kitchen is not known. The serial log was not captured.

## Goals / Non-Goals

**Goals:**
- Never show a shifted screen on wake, whatever caused the shift.
- Cover the known runtime flash writes while the screen is on.
- Make the cause of the next occurrence visible in the log.

**Non-Goals:**
- Preventing the shift. That needs an IRAM-safe RGB ISR, which the prebuilt IDF libraries do not allow.
- Detecting a shift. Nothing in software can observe it: `/screenshot` renders the widget tree, not scan-out.
- Rebuilding on a timer while idle. Rebuilding on wake is enough and costs nothing while dark.

## Decisions

- **One reason-tagged rebuild request, owned by the BSP-neutral side.** Replace the bool in `health.cpp` with a small `display_recovery` module: `request(Reason)` stores the reason in a `std::atomic<uint8_t>` and is safe from any task; `take()` swaps it with "none" and is called by the UI task only. A later request overwrites the reason, which coalesces a burst into one rebuild. The log names the latest reason. This is acceptable because only the fact of a rebuild matters for recovery. Rejected: a queue of reasons, which is unbounded work for no benefit.
- **Wake rebuild is synchronous inside the wake path, not a request.** Both wake sites already run on the UI task. Order: rebuild → `lv_refr_now()` to paint the new framebuffer → `backlight(200)`. The user sees the backlight come on over a finished frame. A pending request is cleared at the same time, so one rebuild covers both. Rejected: raising a request and turning the backlight on immediately, which would show the blank and the repaint.
- **Settings writes raise the request inside `prefs.cpp` setters,** after `Preferences::end()`. One place covers every caller (settings screen, provisioning, web handlers, health). Writes during `setup()` happen before the panel exists. The request stays pending until the UI loop's first check, which costs one extra rebuild at boot. That is harmless (the backlight is still off at first paint) but avoidable: the UI loop takes and discards any request raised before `display_init()`.
- **Firmware writes that end without a reboot** raise a request when the shared "updating firmware" state (`ota::set_active`) goes from active to inactive. Both the LAN and online paths already clear it on failure or abort, so one hook covers them. A successful update reboots, so nothing is needed there.
- **Requests wait while the screen is dark or a firmware write is active.** The UI loop takes a request only when the screen is on and no firmware write is in progress. While dark, the request stays pending and the wake rebuild consumes it, so the online-update install and its bookkeeping writes cause no pointless rebuilds. A rebuild never runs mid-write.
- **The log line moves into the caller** so it can name the reason. The BSP keeps returning success or failure. The `bsp.h` signature becomes `bool rebuild_display()`. The stub returns true and does nothing.

## Risks / Trade-offs

- [Wake is ~0.5 s slower before the backlight turns on] → This is shorter than a touch response users notice, and the picture is correct when it appears. Watch for complaints during the soak.
- [The waking touch is still suppressed through the rebuild] → This is unchanged: suppression holds until the finger lifts, and the rebuild only blocks the UI loop. No touch is lost or replayed.
- [A flash operation not covered (Wi-Fi driver settings writes, cache-disabling reads) shifts the screen while it is on] → The wake rebuild bounds the damage to the current screen-on period. The trigger log narrows down which operation, if a new one is seen.
- [Repeated rebuilds fragment the heap] → Each rebuild frees and reallocates the same framebuffer size. The rc.5 soak exercised one per install. Watch free heap and the largest free block in the soak after this change.

## Migration Plan

Ship in the next prerelease. Soak on Kitchen and Bathroom with online updates enabled. Check the serial log on Bathroom for `wake` and `settings` rebuild lines and for heap stability. Rollback is the normal signed release path.
