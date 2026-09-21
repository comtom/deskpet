#pragma once
#include <Arduino.h>

enum class InputEvent : uint8_t { NONE, ROT_CW, ROT_CCW, BTN_SHORT, BTN_LONG };

// Rotary encoder (quadrature sampled in an ISR on CLK) + push button (SW),
// debounced. Events are queued so fast rotations aren't lost between polls.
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
  bool btnDown_ = false;
  bool longFired_ = false;
  uint32_t btnDownAt_ = 0;

  void enqueue(InputEvent e);
};
