#pragma once

#include "../policy.h"

namespace release::health {

// Run once at boot, before the install-source "?" adoption: decides whether the
// running image is pending confirmation and whether the stored install was rolled
// back (recording that in NVS and in state).
void assess_at_boot();

// The interface task calls this each loop iteration to prove it is alive.
void heartbeat();

// Called about once a second from update_tick (whether or not Online Updates is on):
// confirms the running image once WiFi has been up and the interface task healthy
// for the required time. Never reboots.
void tick();

// True once after the running image was confirmed (a flash write that can leave the
// panel's scan-out shifted). The interface task polls this and rebuilds the display.
bool take_flash_write_event();

// The persisted rolled-back-version memory, for the updater.
RollbackMemory load_rollback_memory();

}  // namespace release::health
