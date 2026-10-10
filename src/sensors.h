#pragma once
#include <Arduino.h>
#include "config.h"
#include <DHT.h>

struct EnvReading {
  float tempC = NAN;
  float hum = NAN;
  bool ok = false;
};

struct GasReading {
  uint16_t raw = 0;      // median-filtered ADC value
  uint16_t baseline = 0; // ambient level captured after warmup
  uint8_t warmPct = 0;   // heater warmup progress 0-100
  bool warming = true;
  bool alarm = false;    // hysteresis state machine output
  uint32_t alarmSince = 0;   // millis when alarm condition first met
};

// DHT11 (3 s poll) + MQ gas module (100 ms median filter, warmup, baseline,
// analog-only alarm with hysteresis and time debounce). Pure state holders:
// main.cpp raises notifications on state transitions.
class Sensors {
 public:
  void begin();
  void update(uint32_t now);  // call every loop
  const EnvReading& env() const { return env_; }
  const GasReading& gas() const { return gas_; }
  bool magnet() const { return hallOn_; }
  int32_t hallDelta() const { return hallDelta_; }
  uint8_t dhtFailStreak() const { return dhtFails_; }
  void forceEnvRead();    // ENV screen button
  void setGasBaseline();  // GAS screen button (also clears the alarm)
  // Update sensors + push transition notifications. Returns true if magnet just triggered.
  bool update_and_notify(uint32_t now);

 private:
  uint16_t median() const;

  DHT dht_{DHT_PIN, DHT11};
  EnvReading env_;
  GasReading gas_;

  uint32_t nextDht_ = 0;
  uint8_t dhtFails_ = 0;

  // MQ: median-of-8 over 100 ms samples.
  static constexpr uint8_t MED_N = 8;
  uint16_t med_[MED_N] = {0};
  uint8_t medIdx_ = 0;
  bool medFull_ = false;
  uint32_t nextMqSample_ = 0;
  uint32_t warmupEnd_ = 0;
  // Hall effect (built-in ESP32 sensor): boot-calibrated baseline + hysteresis.
  int32_t hallSum_ = 0;
  uint8_t hallN_ = 0;
  int32_t hallBase_ = 0;
  bool hallCal_ = false;
  bool hallOn_ = false;
  uint8_t hallRun_ = 0;   // consecutive samples above TRIG (debounce)
  int32_t hallDelta_ = 0; // last |delta|, for logging
  // Transition tracking for notification push (moved from main.cpp).
  bool prevWarming_ = true;
  bool prevGasAlarm_ = false;
  uint8_t prevDhtFails_ = 0;
  bool prevHallOn_ = false;
};
extern Sensors sensors;
