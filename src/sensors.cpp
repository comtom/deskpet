#include "sensors.h"
#include "notify.h"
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
  gas_.alarmSince = 0;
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
      env_.tempC = t + DHT_TEMP_OFFSET_C;
      env_.hum = h;
      env_.ok = true;
      dhtFails_ = 0;
    } else {
      env_.ok = false;
      if (dhtFails_ < 255) dhtFails_++;
      if (dhtFails_ == 1 || dhtFails_ % 10 == 0) {
        Serial.printf("[DHT] read failed (t=%s h=%s, fails=%u)\n",
          isnan(t) ? "NaN" : String(t).c_str(),
          isnan(h) ? "NaN" : String(h).c_str(),
          dhtFails_);
      }
    }
  }

  // --- MQ gas module ------------------------------------------------------
  if (now >= nextMqSample_) {
    nextMqSample_ = now + 100;

    med_[medIdx_] = analogRead(MQ_A0);
    medIdx_ = (medIdx_ + 1) % MED_N;
    if (medIdx_ == 0) medFull_ = true;
    gas_.raw = medFull_ ? median() : 0;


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

    // Alarm: analog ratio only, time-debounced to prevent flapping.
    if (!gas_.warming && gas_.baseline > 0) {
      float ratio = (float)gas_.raw / (float)gas_.baseline;
      if (!gas_.alarm && ratio >= MQ_ALARM_HI) {
        if (gas_.alarmSince == 0) gas_.alarmSince = now;
        if (now - gas_.alarmSince >= ALARM_DEBOUNCE_MS) {
          gas_.alarm = true;
          Serial.printf("[MQ] ALARM raw=%u base=%u ratio=%.2f\n",
            gas_.raw, (uint16_t)gas_.baseline, ratio);
        }
      } else if (gas_.alarm && ratio < MQ_ALARM_LO) {
        gas_.alarm = false;
        gas_.alarmSince = 0;
        Serial.printf("[MQ] CLEAR raw=%u base=%u ratio=%.2f\n",
          gas_.raw, (uint16_t)gas_.baseline, ratio);
      } else if (!gas_.alarm) {
        gas_.alarmSince = 0;
      }
      if (!gas_.alarm && now % 5000 < 100) {
        Serial.printf("[MQ] ok raw=%u base=%u ratio=%.2f\n",
          gas_.raw, (uint16_t)gas_.baseline, ratio);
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

bool Sensors::update_and_notify(uint32_t now) {
  update(now);
  bool magnet_triggered = false;

  // --- Gas warmup transition -----------------------------------------------
  if (gas_.warming != prevWarming_) {
    prevWarming_ = gas_.warming;
    if (!prevWarming_) notify_push(MQ_LABEL, "ready - baseline set", NOTIFY_GAS_READY_MS);
  }

  // --- Gas alarm transition ------------------------------------------------
  if (gas_.alarm != prevGasAlarm_) {
    prevGasAlarm_ = gas_.alarm;
    if (prevGasAlarm_) notify_push("GAS ALARM", "high level detected", NOTIFY_GAS_ALARM_MS);
    else notify_push(MQ_LABEL, "air ok - alarm cleared", NOTIFY_GAS_CLEARED_MS);
  }

  // --- DHT fail transition -------------------------------------------------
  if (dhtFails_ == 3 && prevDhtFails_ < 3) {
    notify_push("DHT ERROR", "no response - check wiring", NOTIFY_DHT_ERROR_MS);
  } else if (dhtFails_ == 0 && prevDhtFails_ >= 3) {
    notify_push("DHT OK", "sensor recovered", NOTIFY_DHT_OK_MS);
  }
  prevDhtFails_ = dhtFails_;

  // --- Magnet transition ---------------------------------------------------
  if (hallOn_ && !prevHallOn_) {
    magnet_triggered = true;
    Serial.printf("[DeskPet] magnet! (delta %d)\n", hallDelta_);
  }
  prevHallOn_ = hallOn_;

  return magnet_triggered;
}
