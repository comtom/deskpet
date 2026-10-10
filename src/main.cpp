#include <Arduino.h>
#include "config.h"
#include <WiFi.h>
#include "display.h"
#include "inputs.h"
#include "webserver.h"
#include "pet.h"
#include "timer.h"

Display display;
Pet pet;
Inputs inputs;
Sensors sensors;
Notify notify;
uint32_t ledUntilGlobal = 0;

Screen screen = Screen::HOME;
bool displayOk = false;
static uint8_t prevDhtFails = 0;
static bool prevWarming = true;
static bool prevGasAlarm = false;

const char* screen_name(Screen s) {
  switch (s) {
    case Screen::HOME: return "PET";
    case Screen::ENV:  return "WEATHER";
    case Screen::GAS:  return "GAS";
    case Screen::INFO: return "INFO";
    case Screen::TIMER: return "TIMER";
  }
  return "?";
}

const Sensors& getSensors() { return sensors; }
const char* pet_mood_name(Mood m) {
  switch (m) {
    case Mood::IDLE:      return "IDLE";
    case Mood::HAPPY:     return "HAPPY";
    case Mood::SLEEPY:    return "SLEEPY";
    case Mood::HOT:       return "HOT";
    case Mood::COLD:      return "COLD";
    case Mood::ALERT:     return "ALERT";
  }
  return "?";
}

bool ntpSynced = false;
bool timeFallback = false;
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[DeskPet] boot");

  notify.begin();
  inputs.begin();
  // WiFi + NTP
  WiFi.begin("BoraBora", "6patas3snorkels");
  { uint32_t start = millis(); while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) { delay(500); Serial.print("."); } }
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP(); Serial.printf(" IP: %d.%d.%d.%d\n", ip[0], ip[1], ip[2], ip[3]);
    configTime(TIMEZONE_OFFSET_HRS * 3600, 0, "pool.ntp.org", "time.nist.gov");
    struct tm t; uint32_t waitEnd = millis() + 5000;
    while (!getLocalTime(&t) && millis() < waitEnd) { delay(100); }
    if (t.tm_year > 70) { ntpSynced = true; Serial.println("[NTP] time synced"); }
    else {
      Serial.println("[NTP] sync failed, using compile-time fallback");
      timeFallback = true;
    }
    webserver_begin();
  } else { Serial.println("[WiFi] connect failed"); }
  // Compile-time fallback when NTP unavailable
  if (!ntpSynced && !timeFallback) {
    timeFallback = true;
    Serial.println("[TIME] using compile-time date");
  }
  sensors.begin();
  pet.begin();
  pinMode(USER_LED_PIN, OUTPUT);
  digitalWrite(USER_LED_PIN, USER_LED_ACTIVE_LOW ? HIGH : LOW);  // LED off

  displayOk = display.begin();
  if (!displayOk) {
    Serial.println("[DeskPet] WARNING: no OLED on I2C (SDA=21 SCL=22, addr 0x3C/0x3D?)");
  } else {
    notify.push("DESKPET", "ready - rotate to explore", 5000);
  }
  notify.push(MQ_LABEL, "warming up 60s", 4000);
}

// Retry NTP sync: connect WiFi if needed, then attempt time sync.
// Called from INFO screen button press.
static void retryNTPSync() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("[TIME] WiFi not connected, connecting...");
    WiFi.begin("BoraBora", "6patas3snorkels");
    { uint32_t start = millis(); while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) { delay(500); Serial.print("."); } }
    if (WiFi.status() != WL_CONNECTED) { Serial.println(" failed"); return; }
    IPAddress ip = WiFi.localIP(); Serial.printf(" IP: %d.%d.%d.%d\n", ip[0], ip[1], ip[2], ip[3]);
  }
  configTime(TIMEZONE_OFFSET_HRS * 3600, 0, "pool.ntp.org", "time.nist.gov");
  struct tm t; uint32_t waitEnd = millis() + 5000;
  while (!getLocalTime(&t) && millis() < waitEnd) { delay(100); }
  if (t.tm_year > 70) { ntpSynced = true; timeFallback = false; Serial.println("[TIME] sync OK"); }
  else { Serial.println("[TIME] sync failed"); }
}

void loop() {
  uint32_t now = millis();
  static bool ledOn = false;

  // --- Input --------------------------------------------------------------
  for (;;) {
    InputEvent ev = inputs.poll(now);
    if (ev == InputEvent::NONE) break;
    pet.wake(now);
    ledUntilGlobal = now + USER_LED_FLASH_MS;
    if (ev == InputEvent::BTN_LONG) Serial.println("[DeskPet] btn long");
    switch (ev) {
      case InputEvent::ROT_CW:
        if (screen == Screen::TIMER && timer_handle_input(screen_name(screen), ev, now)) {
          // rotation consumed by timer setup
        } else {
          screen = (Screen)(((int)screen + 1) % SCREEN_COUNT);
          Serial.printf("[DeskPet] screen -> %d (%s)\n", (int)screen, screen_name(screen));
        }
        break;
      case InputEvent::ROT_CCW:
        if (screen == Screen::TIMER && timer_handle_input(screen_name(screen), ev, now)) {
          // rotation consumed by timer setup
        } else {
          screen = (Screen)(((int)screen + SCREEN_COUNT - 1) % SCREEN_COUNT);
          Serial.printf("[DeskPet] screen -> %d (%s)\n", (int)screen, screen_name(screen));
        }
        break;
      case InputEvent::BTN_SHORT:
        switch (screen) {
          case Screen::HOME:
            pet.poke(now);
            Serial.println("[DeskPet] poked");
            break;
          case Screen::ENV:
            sensors.forceEnvRead();
            notify.push("WEATHER", "reading DHT11 now", 2500);
            break;
          case Screen::GAS:
            sensors.setGasBaseline();
            notify.push(MQ_LABEL, "baseline updated", 3000);
            break;
          case Screen::INFO:
            if (timer.state == TimerState::IDLE || !timer_handle_input(screen_name(screen), ev, now)) {
              retryNTPSync();
            }
            break;
          case Screen::TIMER:
            timer_handle_input(screen_name(screen), ev, now);
        }
        break;
      case InputEvent::BTN_LONG: {
        bool consumed = timer_handle_input(screen_name(screen), ev, now);
        if (consumed) break;
        // Only go home if timer was running/paused (clear action).
        // If timer is IDLE/SETUP, timer_handle_input already handled it.
        screen = Screen::HOME;
        notify.push("DESKPET", "back home", 2000);
        break;
      }
    }
  }

  // --- Web server ---------------------------------------------------------
  webserver_tick();
  // Handle timer screen switch requested by POST /timer?n=N
  if (webserver_timer_switch_requested()) {
    screen = Screen::TIMER;
    Serial.println("[WEB] switched to TIMER screen");
  }

  // --- Sensors + transition notifications ---------------------------------
  sensors.update(now);
  timer_update(now);
  static bool prevMagnet = false;
  if (sensors.magnet() != prevMagnet) {
    prevMagnet = sensors.magnet();
    if (prevMagnet) {
      pet.poke(now);                     // happy face for POKE_HAPPY_MS
      ledUntilGlobal = now + USER_LED_FLASH_MS; // blue LED pulse
      Serial.printf("[DeskPet] magnet! (delta %d)\n", sensors.hallDelta());
    }
  }

  if (sensors.gas().warming != prevWarming) {
    prevWarming = sensors.gas().warming;
    if (!prevWarming) notify.push(MQ_LABEL, "ready - baseline set", 4000);
  }
  if (sensors.gas().alarm != prevGasAlarm) {
    prevGasAlarm = sensors.gas().alarm;
    if (prevGasAlarm) notify.push("GAS ALARM", "high level detected", 6000);
    else notify.push(MQ_LABEL, "air ok - alarm cleared", 4000);
  }
  uint8_t fails = sensors.dhtFailStreak();
  if (fails == 3 && prevDhtFails < 3) {
    notify.push("DHT ERROR", "no response - check wiring", 6000);
  } else if (fails == 0 && prevDhtFails >= 3) {
    notify.push("DHT OK", "sensor recovered", 3000);
  }
  prevDhtFails = fails;

  // --- Pet + UI ------------------------------------------------------------
  pet.update(now, sensors.gas().alarm, sensors.env().tempC, sensors.env().ok);
  notify.tick();
  if (displayOk) {
    display.render(screen, pet, sensors, notify, now);
  }
  static uint32_t lastBeat = 0;
  if (now - lastBeat >= HEARTBEAT_MS) {
    lastBeat = now;
    Serial.printf("[DeskPet] t=%lus heap=%luKB screen=%d mood=%d\n",
                  (unsigned long)(now / 1000), (unsigned long)(ESP.getFreeHeap() / 1024),
                  (int)screen, (int)pet.mood());
  }
  bool wantLed = now < ledUntilGlobal;
  if (wantLed != ledOn) {
    ledOn = wantLed;
    digitalWrite(USER_LED_PIN, USER_LED_ACTIVE_LOW ? !ledOn : ledOn);
  }
  delay(FPS_DELAY_MS);
}
