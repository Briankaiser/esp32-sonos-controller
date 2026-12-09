## Why

Internal RAM still dips to a few KB during TLS fetches. Rebuilding the IDF
libraries with different memory settings was tried on 2026-12-08 and made the
display flicker, so the remaining room is in how the firmware itself spends
internal RAM. Task stacks are the largest block (about 97 KB across ten tasks,
all internal) and nothing reports how much of each is actually used. The online
update task alone holds 12 KB permanently for work that runs about once a day.

## What Changes

- `GET /status` reports, per firmware task, its stack size and the smallest
  free stack seen since boot, so stacks can be right-sized from evidence.
- Online-update work no longer has its own task. The schedule, the check and
  the install run on the existing album-art worker, freeing that task's stack.
  Update behaviour (schedule, idle rule, checks, install, confirmation) is
  unchanged.
- No Home Assistant, no Sonos cloud/OAuth API, no new network traffic.

## Capabilities

### New Capabilities

### Modified Capabilities
- `web-services`: `/status` reports task stack headroom.
- `runtime-architecture`: online-update work shares the album-art worker.

## Impact

- `src/services/task_stacks.{h,cpp}` (new), `src/services/status.cpp`, task
  creation sites, `src/app/sonos/art.{h,cpp}`,
  `src/services/release/device/update_task.{h,cpp}`, `src/main.cpp`.
- An album-art fetch that arrives while an update check is running waits for it
  (about two seconds for a check; an install ends in a restart anyway).
