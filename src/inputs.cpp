#include "inputs.h"
#include "config.h"

namespace {
// One quadrature cycle per detent = 2 edges on CLK.
volatile int32_t encPos = 0;

void IRAM_ATTR onEncEdge() {
  // Sample DT on every CLK edge (2 counts per full cycle).
  if (digitalRead(ENC_DT)) encPos++;
  else encPos--;
}
}  // namespace

void Inputs::begin() {
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onEncEdge, CHANGE);
  pinMode(ENC_DT, INPUT_PULLUP);
  btns_[0].pin = ENC_SW;
  btns_[1].pin = BOOT_BTN_PIN;
}

void Inputs::enqueue(InputEvent e) {
  if (qCount_ < QUEUE) {
    queue_[qTail_] = e;
    qTail_ = (qTail_ + 1) % QUEUE;
    qCount_++;
  }
}

InputEvent Inputs::poll(uint32_t now) {
  // Encoder: one event per detent (2 half-steps).
  int32_t pos = encPos;
  if (pos != lastPos_) {
    int32_t delta = pos - lastPos_;
    lastPos_ = pos;
    if (ENC_INVERT) delta = -delta;
    while (delta <= -2) { enqueue(InputEvent::ROT_CCW); delta += 2; }
    while (delta >= 2)  { enqueue(InputEvent::ROT_CW);  delta -= 2; }
  }

  // Buttons: debounce + short/long split, independent state per pin.
  for (uint8_t i = 0; i < BTN_COUNT; i++) {
    Btn& b = btns_[i];
    bool raw = digitalRead(b.pin) == LOW;
    if (raw && !b.down) {
      b.down = true;
      b.longFired = false;
      b.downAt = now;
    } else if (!raw && b.down) {
      b.down = false;
      if (!b.longFired) enqueue(InputEvent::BTN_SHORT);
    } else if (b.down && !b.longFired && now - b.downAt >= BTN_LONG_MS) {
      b.longFired = true;
      enqueue(InputEvent::BTN_LONG);
    }
  }

  if (qCount_ == 0) return InputEvent::NONE;
  InputEvent e = queue_[qHead_];
  qHead_ = (qHead_ + 1) % QUEUE;
  qCount_--;
  return e;
}
