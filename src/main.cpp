#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "inputs.h"
#include <WiFi.h>
#include "pet.h"
#include "timer.h"
#include "led.h"
#include "webserver.h"

Display display;
Pet pet;
Inputs inputs;
Sensors sensors;
Notify notify;

Screen screen = Screen::HOME;
bool displayOk = false;
bool ntpSynced = false;
bool timeFallback = false;

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n[DeskPet] boot");

  notify.begin();
  inputs.begin();

  // WiFi + NTP — inline because framework only exposes WiFi in main sketch context.
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  { uint32_t start = millis(); while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) { delay(500); Serial.print("."); } }

  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP();
    Serial.printf(" IP: %d.%d.%d.%d\n", ip[0], ip[1], ip[2], ip[3]);
    configTime(TIMEZONE_OFFSET_HRS * 3600, 0, NTP_SERVER_1, NTP_SERVER_2);
    struct tm t; uint32_t waitEnd = millis() + NTP_SYNC_TIMEOUT_MS;
    while (!getLocalTime(&t) && millis() < waitEnd) { delay(100); }

    if (t.tm_year > 70) {
      ntpSynced = true;
      Serial.println("[NTP] time synced");
    } else {
      Serial.println("[NTP] sync failed, using compile-time fallback");
      timeFallback = true;
    }
    webserver_begin();
  } else {
    Serial.println("[WiFi] connect failed");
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
    notify.push("DESKPET", "ready - rotate to explore", NOTIFY_BOOT_MS);
  }
  notify.push(MQ_LABEL, "warming up 60s", NOTIFY_WARMUP_MS);
}

// Retry NTP sync (called from INFO screen when timer not active).
static void retryNTPSync() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("[TIME] WiFi not connected, connecting...");
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    { uint32_t start = millis(); while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) { delay(500); Serial.print("."); } }
    if (WiFi.status() != WL_CONNECTED) { Serial.println(" failed"); return; }
    IPAddress ip = WiFi.localIP();
    Serial.printf(" IP: %d.%d.%d.%d\n", ip[0], ip[1], ip[2], ip[3]);
  }

  configTime(TIMEZONE_OFFSET_HRS * 3600, 0, NTP_SERVER_1, NTP_SERVER_2);
  struct tm t; uint32_t waitEnd = millis() + NTP_SYNC_TIMEOUT_MS;
  while (!getLocalTime(&t) && millis() < waitEnd) { delay(100); }

  if (t.tm_year > 70) {
    ntpSynced = true;
    timeFallback = false;
    Serial.println("[TIME] sync OK");
  } else {
    Serial.println("[TIME] sync failed");
  }
}

void loop() {
  uint32_t now = millis();

  // --- Input dispatch -------------------------------------------------------
  for (;;) {
    InputEvent ev = inputs.poll(now);
    if (ev == InputEvent::NONE) break;
    pet.wake(now);
    led_trigger(USER_LED_FLASH_MS);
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
            notify.push("WEATHER", "reading DHT11 now", NOTIFY_WEATHER_READ_MS);
            break;
          case Screen::GAS:
            sensors.setGasBaseline();
            notify.push(MQ_LABEL, "baseline updated", NOTIFY_BASELINE_MS);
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
        screen = Screen::HOME;
        notify.push("DESKPET", "back home", NOTIFY_HOME_MS);
        break;
      }
    }
  }

  // --- Web server -----------------------------------------------------------
  webserver_tick();
  if (webserver_timer_switch_requested()) {
    screen = Screen::TIMER;
    Serial.println("[WEB] switched to TIMER screen");
  }

  // --- Sensors: update + transition notifications ---------------------------
  bool magnet_triggered = sensors.update_and_notify(now);
  if (magnet_triggered) {
    pet.poke(now);
    led_trigger(USER_LED_FLASH_MS);
  }

  // --- Timer tick -----------------------------------------------------------
  if (timer_update(now) && screen != Screen::HOME) { // timer expired -> show pet partying
    screen = Screen::HOME;
    notify.push("TIMER", "done!", NOTIFY_HOME_MS);
  }
  // --- Pet + UI ------------------------------------------------------------
  pet.update(now, sensors.gas().alarm, sensors.env().tempC, sensors.env().ok);
  notify.tick();
  if (displayOk) {
    display.render(screen, pet, sensors, notify, now);
  }

  // --- Heartbeat logging ----------------------------------------------------
  static uint32_t lastBeat = 0;
  if (now - lastBeat >= HEARTBEAT_MS) {
    lastBeat = now;
    Serial.printf("[DeskPet] t=%lus heap=%luKB screen=%d mood=%d\n",
                  (unsigned long)(now / 1000), (unsigned long)(ESP.getFreeHeap() / 1024),
                  (int)screen, (int)pet.mood());
  }

  // --- LED management -------------------------------------------------------
  led_update(now);

  delay(FPS_DELAY_MS);
}
