#include "display_recovery.h"

#include <Arduino.h>
#include "../bsp/bsp.h"

void display_recovery::rebuild_now(Reason r) {
    take();   // this rebuild satisfies anything already pending
    const bool ok = bsp::rebuild_display();
    Serial.printf("[Display] rebuilt (%s): %s\n", name(r), ok ? "ok" : "FAILED");
}
