#pragma once
#include <Arduino.h>

// VoCat-style on-screen notification queue: short title + body shown as an
// overlay panel until each item expires. Newest items wait in line; the
// oldest is dropped when the queue is full.
class Notify {
 public:
  static constexpr uint8_t MAX_QUEUE = 4;
  static constexpr uint32_t DEFAULT_MS = 4000;

  void begin();
  void push(const char* title, const char* body, uint32_t ms = DEFAULT_MS);
  // Drop expired items. Call once per loop.
  void tick();
  // While the front item is active, fill its text and return true.
  bool current(char* title, size_t tsize, char* body, size_t bsize) const;

 private:
  struct Item {
    char title[20];
    char body[48];
    uint32_t until;
  };
  Item q_[MAX_QUEUE];
  uint8_t head_ = 0;
  uint8_t count_ = 0;
};

void notify_push(const char* title, const char* body, uint32_t ms = Notify::DEFAULT_MS);
