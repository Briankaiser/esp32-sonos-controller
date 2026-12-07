#pragma once

#include <stdint.h>

// Records the last user input (touch or encoder) so background work, such as an
// online firmware update, can wait until the controller has been left alone.
namespace input_activity {

void note();                       // call on any user input (interface task)
uint32_t idle_for_ms();            // ms since the last input (since boot if none)

}  // namespace input_activity
