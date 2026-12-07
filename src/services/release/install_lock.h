#pragma once

// One firmware install at a time. The inactive application slot and the Arduino
// `Update` object are single resources shared by online updates and LAN uploads;
// whichever transport starts first holds the lock until its image is finished or
// discarded, and the other is refused (LAN) or deferred (online).
namespace release {
namespace install_lock {

bool try_acquire();   // true if the caller now holds the lock
void release();       // frees it; call only if try_acquire() returned true
bool held();

}  // namespace install_lock
}  // namespace release
