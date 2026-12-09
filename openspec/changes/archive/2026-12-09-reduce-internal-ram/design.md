## Context

All task stacks are allocated from internal RAM. The prebuilt IDF libraries
cannot be reconfigured without display regressions (tried 2026-12-08), so
savings must come from the firmware's own allocations. Secure fetches are
already serialised by `tls_gate`, so the album-art worker and the update check
never need to run at the same time.

## Decisions

- **Measure first.** A small registry (`task_stacks::track(name, bytes)`) is
  called where each task is created; `/status` reads each task's high-water mark
  with `uxTaskGetStackHighWaterMark` (bytes on this port). Reading it is a local
  memory scan, not a device or network query. Stack sizes are not changed in
  this change — that waits for data from running devices.
- **Update work runs on the art worker.** The art task wakes on a notification
  or once a second and calls a hook set by `main.cpp`
  (`art::set_background_hook`), so `art` does not depend on `release`. The hook
  is `release::update_tick()`: the former task loop body with its state made
  static. Image confirmation (`health::tick`) stays on the same one-second
  cadence. The art stack is 12 KB, the same as the removed update stack, and
  both already run a TLS client on it.
- The task-watchdog relaxation and the non-spinning download loop are kept.

## Risks

- A check delays an art fetch by a couple of seconds; an install blocks art
  until the restart. The install only starts after 60 s without input, behind
  the "Updating firmware" notice.
- The art stack now carries the update call chain (a 4 KB manifest buffer on
  the stack). The new stack reporting is how this is verified on hardware.
