#pragma once
#include <Arduino.h>

enum class InputEvent : uint8_t { NONE, ROT_CW, ROT_CCW, BTN_SHORT, BTN_LONG };

// Rotary encoder (quadrature sampled in an ISR on CLK) + two push buttons
// (encoder SW and the devkit BOOT button), debounced. Events are queued so
// fast rotations aren't lost between polls.
class Inputs {
 public:
  void begin();
  // Call once per loop; returns one pending event, or NONE.
  InputEvent poll(uint32_t now);

 private:
  static constexpr uint8_t QUEUE = 8;
  InputEvent queue_[QUEUE];
  uint8_t qHead_ = 0, qTail_ = 0, qCount_ = 0;
  int32_t lastPos_ = 0;
  struct Btn {
    int pin = -1;
    bool down = false;
    bool longFired = false;
    uint32_t downAt = 0;
  };
  static constexpr uint8_t BTN_COUNT = 2;
  Btn btns_[BTN_COUNT];

  void enqueue(InputEvent e);
};
