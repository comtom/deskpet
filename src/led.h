#pragma once
#include <Arduino.h>

// Manage user LED pin state. Call led_trigger() whenever input event or
// timer expiry needs a flash, then call led_update(now) once per loop.
void led_trigger(uint32_t duration_ms);
void led_update(uint32_t now);
