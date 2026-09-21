#include "inputs.h"
#include "config.h"

namespace {
// One quadrature cycle per detent = 2 edges on CLK.
volatile int32_t encPos = 0;

void onEncEdge() {
  // Sample DT on every CLK edge (2 counts per full cycle).
  if (digitalRead(ENC_DT)) encPos++;
  else encPos--;
}
}  // namespace

void Inputs::begin() {
  pinMode(ENC_SW, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onEncEdge, CHANGE);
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

  // Button: debounce + short/long split.
  bool raw = digitalRead(ENC_SW) == LOW;
  if (raw && !btnDown_) {
    btnDown_ = true;
    longFired_ = false;
    btnDownAt_ = now;
  } else if (!raw && btnDown_) {
    btnDown_ = false;
    if (!longFired_) enqueue(InputEvent::BTN_SHORT);
  } else if (btnDown_ && !longFired_ && now - btnDownAt_ >= BTN_LONG_MS) {
    longFired_ = true;
    enqueue(InputEvent::BTN_LONG);
  }

  if (qCount_ == 0) return InputEvent::NONE;
  InputEvent e = queue_[qHead_];
  qHead_ = (qHead_ + 1) % QUEUE;
  qCount_--;
  return e;
}
