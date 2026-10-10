#include "led.h"
#include "config.h"

static uint32_t led_until = 0;

void led_trigger(uint32_t duration_ms) {
  led_until = millis() + duration_ms;
}

void led_update(uint32_t now) {
  static bool on = false;
  bool wantLed = now < led_until;
  if (wantLed != on) {
    on = wantLed;
    digitalWrite(USER_LED_PIN, USER_LED_ACTIVE_LOW ? !on : on);
  }
}
