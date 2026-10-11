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
bool timer_update(uint32_t now); // returns true when timer expired

// Process input events during INFO/TIMER screen. Returns true if event was consumed.
bool timer_handle_input(const char* screen, InputEvent ev, uint32_t now);

// Return remaining seconds (0 if idle).
uint32_t timer_remaining_secs();
uint32_t timer_remaining_ms();
// Returns true while "DONE" is being shown after expiry (~3s window).
bool timer_expiry_pending();

// Public API — start a timer for n seconds (1-7200). Enters SETUP mode.
// Returns true on success, false if n is out of range.
bool timer_start(uint32_t seconds);

// Enter SETUP mode with default duration (90 min).
void timer_enter_setup();

// Confirm and start from SETUP mode. Returns true if started, false if cancelled (zero).
bool timer_confirm_setup(uint32_t now);

// Pause running or resume paused timer.
void timer_pause(uint32_t now);
void timer_resume(uint32_t now);

// Clear timer (IDLE state). Called on BTN_LONG from TIMER screen.
void timer_clear();

// Cancel SETUP mode (go back to IDLE without starting).
void timer_cancel_setup();

// Adjust duration in SETUP mode by delta_minutes (positive or negative, ±60s steps).
void timer_adjust(int32_t delta_minutes);

// Get current state for serialization.
TimerState timer_get_state();
