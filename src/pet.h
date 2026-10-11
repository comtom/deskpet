#pragma once
#include <Arduino.h>

enum class Mood : uint8_t { IDLE, HAPPY, SLEEPY, HOT, COLD, ALERT, PARTY };
enum class Gaze : uint8_t { LEFT, CENTER, RIGHT };

// The pet: transient moods (poke -> HAPPY) layered on top of an ambient mood
// derived from the environment (gas alarm, temperature, idle time). Handles
// blink and gaze scheduling; rendering lives in Display.
class Pet {
 public:
  void begin();
  // Call every loop with fresh sensor state.
  void update(uint32_t now, bool gasAlarm, float tempC, bool tempValid);
  // Button interaction on the home screen.
  void poke(uint32_t now);
  // Timer expiry celebration — lasts PARTY_DUR_MS, then falls back to ambient.
  void party(uint32_t now);
  // Any input wakes the pet (clears SLEEPY on next update).
  void wake(uint32_t now);
  // Remote pet actions (web server).
  void tickle(uint32_t now);
  void scare(uint32_t now);

  Mood mood() const { return mood_; }
  Gaze gaze() const { return gaze_; }
  bool blinking(uint32_t now) const;

 private:
  void computeAmbient(uint32_t now, bool gasAlarm, float tempC, bool tempValid);

  Mood mood_ = Mood::IDLE;
  Gaze gaze_ = Gaze::CENTER;
  uint32_t moodUntil_ = 0;    // expiry of transient moods (HAPPY)
  uint32_t partyUntil_ = 0;   // expiry of PARTY state
  uint32_t scareUntil_ = 0;   // expiry of ALERT from remote scare
  uint32_t gasAlarmUntil_ = 0; // expiry of ALERT from gas alarm (0 = not set)
  uint32_t nextBlink_ = 0;
  uint32_t blinkEnd_ = 0;
  uint32_t nextGaze_ = 0;
  uint32_t lastInput_ = 0;
};

const char* pet_mood_name(Mood m);
extern Pet pet;
