#pragma once

#include <Arduino.h>

// Registry of the firmware's tasks and their stack sizes, so /status can report
// how much of each stack has actually been used (to right-size them from data).
namespace task_stacks {

// Call right after creating a task. `name` must be the FreeRTOS task name and a
// string literal (the pointer is kept).
void track(const char* name, uint32_t stack_bytes);

// `"task_stacks": { "Art": {"size": 12288, "min_free": 5120}, ... },` — with a
// trailing comma, for splicing into /status. Reads each task's stack high-water
// mark (a local memory scan; no network or speaker queries).
String json_fragment();

}  // namespace task_stacks
