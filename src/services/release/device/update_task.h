#pragma once

namespace release {

// Starts the core-0 task that runs the online-update schedule: while Online
// Updates is on and WiFi is up it checks for a release, and installs an eligible
// one when the controller is idle. Idle (does nothing, opens no connection) while
// the setting is off.
void start_update_task();

}  // namespace release
