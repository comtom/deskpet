#pragma once
#include "inputs.h"
#include <Arduino.h>

enum class TimerState : uint8_t { IDLE, RUNNING, PAUSED, SETUP };

struct TimerData {
    TimerState state = TimerState::IDLE;
    uint32_t target_ms = 0;   // millis() when timer expires
    uint32_t remaining_ms = 0; // total remaining (used on pause/resume)
};

extern TimerData timer;

// Called once per loop with current millis().
void timer_update(uint32_t now);

// Process input events during INFO screen. Returns true if event was consumed.
bool timer_handle_input(const char* screen, InputEvent ev, uint32_t now);

// Return remaining seconds (0 if idle).
uint32_t timer_remaining_secs();
uint32_t timer_remaining_ms();
