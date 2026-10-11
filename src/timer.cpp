#include "timer.h"
#include "config.h"
#include <Arduino.h>

#include "pet.h"
#include "led.h"
TimerData timer;
static uint32_t expiry_pending_ms = 0; // show "DONE" briefly after expiry

bool timer_update(uint32_t now) {
    bool expired = false;
    if (timer.state == TimerState::RUNNING && timer.target_ms > 0) {
        if (now >= timer.target_ms) {
            // Timer expired
            timer.state = TimerState::IDLE;
            timer.target_ms = 0;
            expiry_pending_ms = now + 3000u; // show "DONE" for 3s
            led_trigger(TIMER_EXPIRY_LED_MS);
            pet.party(now);
            Serial.println("[TIMER] expired");
            expired = true;
        }
    } else {
        // Countdown "DONE" display
        if (expiry_pending_ms > 0 && now >= expiry_pending_ms) {
            expiry_pending_ms = 0;
        }
    }
    return expired;
}

void timer_enter_setup() {
    timer.state = TimerState::SETUP;
    timer.remaining_ms = 90 * 60 * 1000u; // default 1h30m
    Serial.println("[TIMER] setup");
}

bool timer_confirm_setup(uint32_t now) {
    if (timer.remaining_ms > 0) {
        timer.target_ms = now + timer.remaining_ms;
        timer.state = TimerState::RUNNING;
        Serial.printf("[TIMER] started: %lu s\n", (unsigned long)(timer.remaining_ms / 1000));
        return true;
    } else {
        timer.state = TimerState::IDLE;
        Serial.println("[TIMER] setup cancelled (zero)");
        return false;
    }
}

void timer_pause(uint32_t now) {
    if (timer.state == TimerState::PAUSED) {
        // Resume: recalc target from remaining
        timer.target_ms = now + timer.remaining_ms;
        timer.state = TimerState::RUNNING;
        Serial.println("[TIMER] resume");
    } else {
        // Pause: save remaining
        timer.remaining_ms = timer.target_ms - now;
        timer.state = TimerState::PAUSED;
        Serial.println("[TIMER] pause");
    }
}

void timer_resume(uint32_t now) {
    if (timer.state == TimerState::PAUSED) {
        timer.target_ms = now + timer.remaining_ms;
        timer.state = TimerState::RUNNING;
        Serial.println("[TIMER] resume");
    }
}

void timer_clear() {
    timer.state = TimerState::IDLE;
    timer.target_ms = 0;
    timer.remaining_ms = 0;
    Serial.println("[TIMER] cleared, going home");
}

void timer_cancel_setup() {
    timer.state = TimerState::IDLE;
    Serial.println("[TIMER] setup cancelled");
}

void timer_adjust(int32_t delta_minutes) {
    if (timer.state == TimerState::SETUP) {
        int32_t delta_ms = delta_minutes * 60 * 1000;
        int32_t new_val = (int32_t)timer.remaining_ms + delta_ms;
        if (new_val < 60 * 1000) new_val = 60 * 1000;
        if (new_val > 7200 * 1000) new_val = 7200 * 1000;
        timer.remaining_ms = (uint32_t)new_val;
        Serial.printf("[TIMER] adjust %+dm: %lu s\n", delta_minutes, (unsigned long)(timer.remaining_ms / 1000));
    }
}

bool timer_start(uint32_t seconds) {
    if (seconds < 1 || seconds > 7200) return false;
    timer.state = TimerState::SETUP;
    timer.remaining_ms = seconds * 1000u;
    Serial.printf("[TIMER] set via web: %d s\n", seconds);
    return true;
}

TimerState timer_get_state() {
    return timer.state;
}

bool timer_handle_input(const char* scr, InputEvent ev, uint32_t now) {
    bool onTimerScreen = (scr != nullptr && strcmp(scr, "TIMER") == 0);
    bool onInfoScreen = (scr != nullptr && strcmp(scr, "INFO") == 0);
    if (!onTimerScreen && !onInfoScreen) return false;

    switch (ev) {
        case InputEvent::ROT_CW:
            timer_adjust(1);
            return onTimerScreen && (timer.state == TimerState::SETUP);

        case InputEvent::ROT_CCW:
            timer_adjust(-1);
            return onTimerScreen && (timer.state == TimerState::SETUP);

        case InputEvent::BTN_SHORT: {
            if (onTimerScreen) {
                switch (timer.state) {
                    case TimerState::IDLE:
                        timer_enter_setup();
                        return true;
                    case TimerState::RUNNING:
                    case TimerState::PAUSED:
                        timer_pause(now);
                        return true;
                    case TimerState::SETUP:
                        return timer_confirm_setup(now);
                    default:
                        break;
                }
            }
            // On INFO screen: only handle if timer consumed it, else fall through to retryNTPSync
            if (onInfoScreen && timer.state != TimerState::IDLE) {
                timer_pause(now);
                return true;
            }
            return false;
        }

        case InputEvent::BTN_LONG: {
            switch (timer.state) {
                case TimerState::RUNNING:
                case TimerState::PAUSED:
                    timer_clear();
                    return false; // let main.cpp switch to HOME
                case TimerState::SETUP:
                    timer_cancel_setup();
                    return true; // don't switch to HOME
                case TimerState::IDLE:
                    return false; // fall through to existing behavior
            }
            break;
        }

        default:
            return false;
    }
}

uint32_t timer_remaining_secs() {
    if (timer.state == TimerState::IDLE) return 0;
    uint32_t now = millis();
    if (timer.state == TimerState::RUNNING && timer.target_ms > 0) {
        return (timer.target_ms > now) ? (timer.target_ms - now) / 1000 : 0;
    }
    if (timer.state == TimerState::PAUSED || timer.state == TimerState::SETUP) {
        return timer.remaining_ms / 1000;
    }
    return 0;
}

uint32_t timer_remaining_ms() {
    if (timer.state == TimerState::IDLE) return 0;
    uint32_t now = millis();
    if (timer.state == TimerState::RUNNING && timer.target_ms > 0) {
        return (timer.target_ms > now) ? (timer.target_ms - now) : 0;
    }
    if (timer.state == TimerState::PAUSED || timer.state == TimerState::SETUP) {
        return timer.remaining_ms;
    }
    return 0;
}

bool timer_expiry_pending() {
    return expiry_pending_ms > 0;
}
