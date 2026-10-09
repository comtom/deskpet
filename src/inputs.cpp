#include "inputs.h"
#include "config.h"

// Debounced quadrature decoder. Hardware has pull-downs on CLK/DT (R2, R3).
// Each detent produces a clean LOW→HIGH→LOW pulse on CLK.
// FALLING edge = end of pulse; DT state at that moment gives direction.
volatile int32_t encPos = 0;
static volatile uint32_t lastEdgeTime = 0;
#define ENC_DEBOUNCE_US  500  // 0.5 ms bounce filter

void IRAM_ATTR onEncEdge() {
  uint32_t now = micros();
  if (now - lastEdgeTime < ENC_DEBOUNCE_US) return;
  lastEdgeTime = now;

  bool dt = digitalRead(ENC_DT);
  if (dt) {
    // DT high at falling edge = CW step
    encPos++;
  } else {
    // DT low at falling edge = CCW step
    encPos--;
  }
}

void Inputs::begin() {
  pinMode(ENC_SW, INPUT_PULLUP);
  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ENC_CLK), onEncEdge, FALLING);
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
  // Encoder: one event per detent. Each FALLING edge = 1 count.
  int32_t pos = encPos;
  if (pos != lastPos_) {
    int32_t delta = pos - lastPos_;
    lastPos_ = pos;
    if (ENC_INVERT) delta = -delta;
    while (delta <= -1) { enqueue(InputEvent::ROT_CCW); delta++; }
    while (delta >= 1)  { enqueue(InputEvent::ROT_CW);  delta--; }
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
