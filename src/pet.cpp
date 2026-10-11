#include "pet.h"
#include "config.h"

const char* pet_mood_name(Mood m) {
  switch (m) {
    case Mood::IDLE:      return "IDLE";
    case Mood::HAPPY:     return "HAPPY";
    case Mood::SLEEPY:    return "SLEEPY";
    case Mood::HOT:       return "HOT";
    case Mood::COLD:      return "COLD";
    case Mood::ALERT:     return "ALERT";
    case Mood::PARTY:     return "PARTY";
  }
  return "?";
}

void Pet::begin() {
  uint32_t now = millis();
  lastInput_ = now;
  nextBlink_ = now + random(BLINK_MIN_MS, BLINK_MAX_MS);
  nextGaze_ = now + random(GAZE_MIN_MS, GAZE_MAX_MS);
}

void Pet::update(uint32_t now, bool gasAlarm, float tempC, bool tempValid) {
  // Transient moods (HAPPY, PARTY, ALERT-from-scare/gas) expire back to ambient.
  if ((mood_ == Mood::HAPPY && now >= moodUntil_) ||
      (mood_ == Mood::PARTY && now >= partyUntil_) ||
      (mood_ == Mood::ALERT && now >= scareUntil_ && now >= gasAlarmUntil_)) {
    computeAmbient(now, gasAlarm, tempC, tempValid);
  } else if (!moodUntil_ && !partyUntil_ && !scareUntil_ && !gasAlarmUntil_) {
    // No active transient timer — re-evaluate ambient live.
    computeAmbient(now, gasAlarm, tempC, tempValid);
  }
  // Blinking (skipped while sleeping: eyes are already half-closed).
  if (now >= nextBlink_) {
    blinkEnd_ = now + BLINK_DUR_MS;
    nextBlink_ = now + random(BLINK_MIN_MS, BLINK_MAX_MS);
  }

  // Occasional gaze drift.
  if (now >= nextGaze_) {
    static const Gaze opts[3] = {Gaze::LEFT, Gaze::CENTER, Gaze::RIGHT};
    gaze_ = opts[random(0, 3)];
    nextGaze_ = now + random(GAZE_MIN_MS, GAZE_MAX_MS);
  }
}

void Pet::poke(uint32_t now) {
  mood_ = Mood::HAPPY;
  moodUntil_ = now + POKE_HAPPY_MS;
  lastInput_ = now;
}

void Pet::party(uint32_t now) {
  mood_ = Mood::PARTY;
  partyUntil_ = now + PARTY_DUR_MS;
  lastInput_ = now;
}
void Pet::tickle(uint32_t now) {
  // 3 rapid pokes at 250ms intervals. Each extends HAPPY and resets idle timer.
  for (int i = 0; i < 3; i++) {
    uint32_t t = now + i * 250u;
    mood_ = Mood::HAPPY;
    moodUntil_ = t + POKE_HAPPY_MS;
    lastInput_ = t;
  }
}

void Pet::scare(uint32_t now) {
  mood_ = Mood::ALERT;
  scareUntil_ = now + 4000u;
  gaze_ = Gaze::CENTER;   // lock eyes forward
  lastInput_ = now;
}

void Pet::wake(uint32_t now) {
  lastInput_ = now;
}

bool Pet::blinking(uint32_t now) const {
  return mood_ != Mood::SLEEPY && mood_ != Mood::PARTY && mood_ != Mood::ALERT && now < blinkEnd_;
}

void Pet::computeAmbient(uint32_t now, bool gasAlarm, float tempC, bool tempValid) {
  if (gasAlarm) {
    mood_ = Mood::ALERT;
    gasAlarmUntil_ = now + ALARM_DEBOUNCE_MS;
  } else {
    gasAlarmUntil_ = 0;
    if (tempValid && tempC >= HOT_TEMP_C) {
      mood_ = Mood::HOT;
    } else if (tempValid && tempC <= COLD_TEMP_C) {
      mood_ = Mood::COLD;
    } else if (now - lastInput_ > SLEEP_AFTER_MS) {
      mood_ = Mood::SLEEPY;
    } else {
      mood_ = Mood::IDLE;
    }
  }
}
