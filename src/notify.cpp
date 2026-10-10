#include "notify.h"
extern Notify notify;

void Notify::begin() {
  head_ = 0;
  count_ = 0;
}

void Notify::push(const char* title, const char* body, uint32_t ms) {
  if (count_ < MAX_QUEUE) {
    Item& it = q_[(head_ + count_) % MAX_QUEUE];
    strncpy(it.title, title, sizeof(it.title) - 1);
    it.title[sizeof(it.title) - 1] = '\0';
    strncpy(it.body, body, sizeof(it.body) - 1);
    it.body[sizeof(it.body) - 1] = '\0';
    it.until = millis() + ms;
    count_++;
  } else {
    // Full: drop the oldest, then append.
    head_ = (head_ + 1) % MAX_QUEUE;
    count_--;
    push(title, body, ms);
  }
}

void Notify::tick() {
  while (count_ > 0 && q_[head_].until <= millis()) {
    head_ = (head_ + 1) % MAX_QUEUE;
    count_--;
  }
}

bool Notify::current(char* title, size_t tsize, char* body, size_t bsize) const {
  if (count_ == 0 || tsize == 0 || bsize == 0) return false;
  const Item& it = q_[head_];
  strncpy(title, it.title, tsize);
  title[tsize - 1] = '\0';
  strncpy(body, it.body, bsize);
  body[bsize - 1] = '\0';
  return true;
}

void notify_push(const char* title, const char* body, uint32_t ms) {
  notify.push(title, body, ms);
}
