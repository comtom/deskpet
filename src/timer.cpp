#include "timer.h"
#include "config.h"
#include <Arduino.h>

extern uint32_t ledUntilGlobal;
TimerData timer;

void timer_update(uint32_t now) {
    if (timer.state == TimerState::RUNNING && timer.target_ms > 0) {
        if (now >= timer.target_ms) {
            // Timer expired
            timer.state = TimerState::IDLE;
            timer.target_ms = 0;
            ledUntilGlobal = now + 30000u;  // blink LED for 30s
            Serial.println("[TIMER] expired");
        }
    }
}

bool timer_handle_input(const char* scr, InputEvent ev, uint32_t now) {
    bool onTimerScreen = (scr != nullptr && strcmp(scr, "TIMER") == 0);
    bool onInfoScreen = (scr != nullptr && strcmp(scr, "INFO") == 0);
    if (!onTimerScreen && !onInfoScreen) return false;

    switch (ev) {
        case InputEvent::ROT_CW:
            if (timer.state == TimerState::SETUP) {
                timer.remaining_ms += 60 * 1000u; // +1 minute
                if (timer.remaining_ms > 7200 * 1000u) timer.remaining_ms = 7200 * 1000u;
                Serial.printf("[TIMER] setup +1m: %lu s\n", (unsigned long)(timer.remaining_ms / 1000));
                return true;
            }
            return false;

        case InputEvent::ROT_CCW:
            if (timer.state == TimerState::SETUP) {
                if (timer.remaining_ms >= 60 * 1000u) timer.remaining_ms -= 60 * 1000u; // -1 minute
                Serial.printf("[TIMER] setup -1m: %lu s\n", (unsigned long)(timer.remaining_ms / 1000));
                return true;
            }
            return false;

        case InputEvent::BTN_SHORT: {
            // On TIMER screen: same as INFO (pause/resume/confirm/cancel)
            if (onTimerScreen) {
                switch (timer.state) {
                    case TimerState::IDLE:
                        timer.state = TimerState::SETUP;
                        timer.remaining_ms = 90 * 60 * 1000u; // default 1h30m
                        Serial.println("[TIMER] setup");
                        return true;
                    case TimerState::RUNNING:
                    case TimerState::PAUSED: {
                        if (timer.state == TimerState::PAUSED) {
                            timer.target_ms = now + timer.remaining_ms;
                            timer.state = TimerState::RUNNING;
                            Serial.println("[TIMER] resume");
                        } else {
                            timer.remaining_ms = timer.target_ms - now;
                            timer.state = TimerState::PAUSED;
                            Serial.println("[TIMER] pause");
                        }
                        return true;
                    }
                    case TimerState::SETUP:
                        if (timer.remaining_ms > 0) {
                            timer.target_ms = now + timer.remaining_ms;
                            timer.state = TimerState::RUNNING;
                            Serial.printf("[TIMER] started: %lu s\n", (unsigned long)(timer.remaining_ms / 1000));
                        } else {
                            timer.state = TimerState::IDLE;
                            Serial.println("[TIMER] setup cancelled (zero)");
                        }
                        return true;
                    default:
                        break;
                }
            }
            // On INFO screen: only handle if timer consumed it, else fall through to retryNTPSync
            if (onInfoScreen && timer.state != TimerState::IDLE) {
                switch (timer.state) {
                    case TimerState::RUNNING:
                    case TimerState::PAUSED:
                        if (timer.state == TimerState::PAUSED) {
                            timer.target_ms = now + timer.remaining_ms;
                            timer.state = TimerState::RUNNING;
                            Serial.println("[TIMER] resume");
                        } else {
                            timer.remaining_ms = timer.target_ms - now;
                            timer.state = TimerState::PAUSED;
                            Serial.println("[TIMER] pause");
                        }
                        return true;
                    default:
                        break;
                }
            }
            return false;
        }

        case InputEvent::BTN_LONG: {
            bool consumed = false;
            switch (timer.state) {
                case TimerState::RUNNING:
                case TimerState::PAUSED:
                    timer.state = TimerState::IDLE;
                    timer.target_ms = 0;
                    timer.remaining_ms = 0;
                    Serial.println("[TIMER] cleared, going home");
                    consumed = false; // let main.cpp switch to HOME
                    break;
                case TimerState::SETUP:
                    timer.state = TimerState::IDLE;
                    Serial.println("[TIMER] setup cancelled");
                    consumed = true; // don't switch to HOME
                    break;
                case TimerState::IDLE:
                    consumed = false; // fall through to existing behavior
                    break;
            }
            return consumed;
        }

        default:
            return false;
    }
}

uint32_t timer_remaining_secs() {
    if (timer.state == TimerState::IDLE) return 0;
    uint32_t now = millis();
    if (timer.state == TimerState::RUNNING && timer.target_ms > 0) {
        uint32_t rem = (timer.target_ms > now) ? (timer.target_ms - now) : 0;
        return rem / 1000;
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
