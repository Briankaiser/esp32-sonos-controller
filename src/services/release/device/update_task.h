#pragma once

namespace release {

// One step of the online-update work: confirms a pending image when it has proven
// healthy and, while Online Updates is on and WiFi is up, runs the check schedule
// (and the install, when the controller is idle). Does nothing and opens no
// connection while the setting is off.
//
// Call about once a second from a core-0 worker with a TLS-capable stack — the
// album-art task (see art::set_background_hook). There is no dedicated update
// task. A check blocks the caller for a couple of seconds; an install blocks it
// until the device restarts.
void update_tick();

}  // namespace release
