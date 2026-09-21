#include "sensors.h"
#include "config.h"

void Sensors::begin() {
  dht_.begin();
  pinMode(MQ_D0, INPUT);
  warmupEnd_ = millis() + MQ_WARMUP_MS;
  nextDht_ = millis() + 1000;  // first DHT read after 1 s
}

void Sensors::forceEnvRead() {
  nextDht_ = 0;
}

void Sensors::setGasBaseline() {
  if (gas_.warming) return;
  gas_.baseline = median();
  gas_.alarm = false;
  digRun_ = 0;
}

uint16_t Sensors::median() const {
  uint16_t tmp[MED_N];
  memcpy(tmp, med_, sizeof(tmp));
  for (uint8_t i = 1; i < MED_N; i++) {
    uint16_t v = tmp[i];
    uint8_t j = i;
    while (j > 0 && tmp[j - 1] > v) {
      tmp[j] = tmp[j - 1];
      j--;
    }
    tmp[j] = v;
  }
  return (tmp[3] + tmp[4]) / 2;
}

void Sensors::update(uint32_t now) {
  // --- DHT11 -------------------------------------------------------------
  if (now >= nextDht_) {
    nextDht_ = now + DHT_INTERVAL_MS;
    float t = dht_.readTemperature();
    float h = dht_.readHumidity();
    if (!isnan(t) && !isnan(h)) {
      env_.tempC = t;
      env_.hum = h;
      env_.ok = true;
      dhtFails_ = 0;
    } else {
      env_.ok = false;
      if (dhtFails_ < 255) dhtFails_++;
    }
  }

  // --- MQ gas module ------------------------------------------------------
  if (now >= nextMqSample_) {
    nextMqSample_ = now + 100;

    med_[medIdx_] = analogRead(MQ_A0);
    medIdx_ = (medIdx_ + 1) % MED_N;
    if (medIdx_ == 0) medFull_ = true;
    gas_.raw = medFull_ ? median() : 0;

    // D0 trigger with ~300 ms debounce.
    bool dig = digitalRead(MQ_D0) == (MQ_ACTIVE_LOW ? LOW : HIGH);
    if (dig == gas_.digital) {
      if (digRun_ < 255) digRun_++;
    } else {
      digRun_ = 1;
    }
    if (digRun_ >= 3) gas_.digital = dig;

    // Heater warmup, then capture the ambient baseline once.
    if (now < warmupEnd_) {
      gas_.warming = true;
      gas_.warmPct = 100 - (uint8_t)((warmupEnd_ - now) * 100u / MQ_WARMUP_MS);
    } else {
      gas_.warming = false;
      if (gas_.baseline == 0) {
        gas_.baseline = gas_.raw > 0 ? gas_.raw : 1;
      }
    }

    // Alarm state machine with hysteresis.
    if (!gas_.warming && gas_.baseline > 0) {
      float ratio = (float)gas_.raw / (float)gas_.baseline;
      if (!gas_.alarm && (gas_.digital || ratio >= MQ_ALARM_HI)) {
        gas_.alarm = true;
      } else if (gas_.alarm && !gas_.digital && ratio < MQ_ALARM_LO) {
        gas_.alarm = false;
      }
    }
  }

  // --- Hall effect (magnet) -------------------------------------------------
  if (!hallCal_) {
    hallSum_ += hallRead();
    if (++hallN_ >= HALL_SAMPLES) {
      hallBase_ = hallSum_ / hallN_;
      hallCal_ = true;
      Serial.printf("[DeskPet] hall baseline %d\n", (int)hallBase_);
    }
  } else {
    int32_t delta = hallRead() - hallBase_;
    if (delta < 0) delta = -delta;
    hallDelta_ = delta;
    if (!hallOn_) {
      hallRun_ = (delta >= HALL_TRIG) ? (hallRun_ < 255 ? hallRun_ + 1 : 255) : 0;
      if (hallRun_ >= HALL_CONFIRM) hallOn_ = true;
    } else if (delta < HALL_RELEASE) {
      hallOn_ = false;
    }
  }
}
