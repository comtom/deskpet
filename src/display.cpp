#include <WiFi.h>
#include "display.h"
#include "config.h"
// Time formatting for NTP clock.

#include <Wire.h>
#include "timer.h"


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
bool Display::begin() {
  Wire.begin(OLED_SDA, OLED_SCL);
  static const uint8_t addrs[2] = {OLED_I2C_ADDR, 0x3D};
  for (uint8_t i = 0; i < 2; i++) {
    if (Wire.requestFrom(addrs[i], (uint8_t)1) > 0) {  // device ACKed
      u8g2_.setI2CAddress(addrs[i] << 1);
      u8g2_.begin();
      u8g2_.setContrast(255);
      u8g2_.setFont(u8g2_font_6x10_tr);
      return true;
    }
  }
  return false;
}

void Display::render(Screen s, const Pet& pet, const Sensors& sensors, const Notify& notify, uint32_t now) {
  u8g2_.firstPage();
  do {
    switch (s) {
      case Screen::HOME: drawHome(pet, sensors, now); break;
      case Screen::ENV:  drawEnv(sensors); break;
      case Screen::GAS:  drawGas(sensors, now); break;
      case Screen::INFO: drawInfo(now); break;
      case Screen::TIMER: drawTimer(now, sensors); break;
    }
    char title[20] = {0};
    char body[48] = {0};
    if (notify.current(title, sizeof(title), body, sizeof(body))) {
      drawNotifyPanel(title, body);
    }
  } while (u8g2_.nextPage());
}

void Display::drawBar(const char* title) {
  u8g2_.setDrawColor(1);
  u8g2_.setFont(u8g2_font_6x10_tr);
  u8g2_.drawStr(0, 9, title);
  u8g2_.drawLine(0, 12, 127, 12);
}
void Display::drawTime(const char* title) {
  u8g2_.setDrawColor(1);
  u8g2_.setFont(u8g2_font_6x10_tr);
  extern bool ntpSynced;
  extern bool timeFallback;
  if (ntpSynced) {
    int32_t tz_secs = (int32_t)TIMEZONE_OFFSET_HRS * 3600;
    time_t t_val = time(nullptr) + tz_secs;
    struct tm t;
    gmtime_r(&t_val, &t);
    char buf[7];
    snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    u8g2_.drawStr(0, 9, buf);
  } else if (timeFallback) {
    static const char* months[] = {"Jan","Feb","Mar","Apr","May","Jun",
                                   "Jul","Aug","Sep","Oct","Nov","Dec"};
    int day, year; char mon[4];
    sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
    int m = 0;
    for (int i = 0; i < 12; i++) { if (strcmp(months[i], mon) == 0) { m = i + 1; break; } }
    char buf[24];
    snprintf(buf, sizeof(buf), "%02d/%02d/%02d %s", day, m, year % 100, __TIME__);
  }
  if (title[0]) {
    u8g2_.drawStr(127 - u8g2_.getStrWidth(title), 9, title);
  }
  u8g2_.drawLine(0, 12, 127, 12);
}

void Display::drawHint(const char* text) {
  u8g2_.setDrawColor(1);
  u8g2_.setFont(u8g2_font_5x8_tr);
  u8g2_.drawStr((128 - u8g2_.getStrWidth(text)) / 2, 61, text);
}

void Display::drawHome(const Pet& pet, const Sensors& sensors, uint32_t now) {
  // Time at left (NTP epoch from main.cpp global).
  drawTime("");

  // Temperature + humidity readout (Celsius only).
  char buf[16];
  if (sensors.env().ok) {
    snprintf(buf, sizeof(buf), "%.0fC %.0f%%", sensors.env().tempC, sensors.env().hum);
  } else {
    snprintf(buf, sizeof(buf), "-- --");
  }
  u8g2_.setFont(u8g2_font_5x8_tr);
  u8g2_.drawStr(127 - u8g2_.getStrWidth(buf), 9, buf);

  drawFace(pet, now);

  if (sensors.gas().alarm && (now % 600) < 400) {
    drawHint("!! GAS ALARM !!");
  } else {
    drawHint("rot:menu  btn:poke");
  }
}

void Display::drawEnv(const Sensors& sensors) {
  drawBar("WEATHER");
  U8G2& g = u8g2_;
  const EnvReading& e = sensors.env();
  if (!e.ok) {
    g.setFont(u8g2_font_7x13B_tr);
    g.drawStr((128 - g.getStrWidth("DHT ERROR")) / 2, 34, "DHT ERROR");
    g.setFont(u8g2_font_5x8_tr);
    g.drawStr((128 - g.getStrWidth("check wiring")) / 2, 48, "check wiring");
  } else {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.0f", e.tempC);
    g.setFont(u8g2_font_7x13B_tr);
    g.drawStr(12, 34, "TEMP");
    g.drawStr(56, 34, buf);
    g.drawStr(96, 34, "C");
    snprintf(buf, sizeof(buf), "%.0f", e.hum);
    g.drawStr(12, 52, "HUMID");
    g.drawStr(56, 52, buf);
    g.drawStr(96, 52, "%");
  }
  drawHint("btn:read now");
}

void Display::drawGas(const Sensors& sensors, uint32_t now) {
  drawBar(MQ_LABEL " MONITOR");
  U8G2& g = u8g2_;
  const GasReading& gs = sensors.gas();

  // Alarm state chip in the top bar (blinking inverted box).
  bool blinkOn = (now % 600) < 400;
  if (gs.alarm && blinkOn) {
    g.setDrawColor(1);
    g.drawBox(78, 1, 49, 11);
    g.setDrawColor(0);
    g.setFont(u8g2_font_5x8_tr);
    g.drawStr((127 - g.getStrWidth("ALARM!")) / 2 + 1, 9, "ALARM!");
  } else {
    g.setDrawColor(1);
    g.setFont(u8g2_font_5x8_tr);
    g.drawStr(127 - g.getStrWidth("OK"), 9, "OK");
  }

  if (gs.warming) {
    g.setFont(u8g2_font_6x10_tr);
    g.drawStr((128 - g.getStrWidth("WARMING UP...")) / 2, 30, "WARMING UP...");
    g.drawFrame(14, 36, 100, 8);
    g.drawBox(15, 37, (uint16_t)(98u * gs.warmPct / 100u), 6);
    drawHint("heater stabilizing");
    return;
  }

  // Bar scale: baseline = half bar, 2x baseline = full.
  uint16_t pct = 0;
  if (gs.baseline > 0) {
    uint32_t p = (uint32_t)gs.raw * 100u / gs.baseline / 2u;
    pct = p > 100 ? 100 : (uint16_t)p;
  }
  g.drawFrame(14, 20, 100, 10);
  g.drawBox(15, 21, (uint16_t)(98u * pct / 100u), 8);
  g.drawLine(64, 18, 64, 32);  // baseline marker

  char buf[24];
  g.setFont(u8g2_font_5x8_tr);
  snprintf(buf, sizeof(buf), "raw %u", gs.raw);
  g.drawStr(14, 44, buf);
  snprintf(buf, sizeof(buf), "base %u", gs.baseline);
  g.drawStr(70, 44, buf);

  if (gs.alarm) {
    // Flashing full-screen border while the alarm is active.
    if (blinkOn) g.drawFrame(1, 1, 126, 62);
  }
  drawHint("btn:set baseline");
}
void Display::drawInfo(uint32_t now) {
  u8g2_.setFont(u8g2_font_5x8_tr);
  u8g2_.drawStr(110, 9, "v0.1");
  drawBar("INFO");
  U8G2& g = u8g2_;
  char buf[24];

  // Date/time (timer shown on dedicated TIMER screen)
  extern bool ntpSynced;
  extern bool timeFallback;
  if (ntpSynced) {
    int32_t tz_secs = (int32_t)TIMEZONE_OFFSET_HRS * 3600;
    time_t t_val = time(nullptr) + tz_secs;
    struct tm t;
    gmtime_r(&t_val, &t);
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &t);
    g.setFont(u8g2_font_6x10_tr);
    g.drawStr(12, 24, buf);
  } else if (timeFallback) {
    char tbuf[6];
    strncpy(tbuf, __TIME__, 5); tbuf[5] = '\0';
    snprintf(buf, sizeof(buf), "built: %s %s", __DATE__, tbuf);
    g.setFont(u8g2_font_5x8_tr);
    g.drawStr(12, 24, buf);
  } else {
    snprintf(buf, sizeof(buf), "no NTP");
    g.setFont(u8g2_font_5x8_tr);
    g.drawStr(12, 24, buf);
  }

  // Uptime
  uint32_t s = now / 1000;
  snprintf(buf, sizeof(buf), "up %02u:%02u:%02u", (unsigned)(s / 3600), (unsigned)((s / 60) % 60), (unsigned)(s % 60));
  g.setFont(u8g2_font_6x10_tr);
  g.drawStr(12, 36, buf);

  // Heap
  snprintf(buf, sizeof(buf), "heap %u KB", (unsigned)(ESP.getFreeHeap() / 1024));
  g.setFont(u8g2_font_6x10_tr);
  g.drawStr(12, 48, buf);

  // WiFi status + IP
  g.setFont(u8g2_font_6x10_tr);
  if (WiFi.status() == WL_CONNECTED) {
    IPAddress ip = WiFi.localIP();
    snprintf(buf, sizeof(buf), "wifi %d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
  } else {
    snprintf(buf, sizeof(buf), "no wifi");
  }
  g.drawStr(12, 60, buf);
}

void Display::drawTimer(uint32_t now, const Sensors& sensors) {
  U8G2& g = u8g2_;
  extern TimerData timer;
  uint32_t rem = timer_remaining_ms();
  char tbuf[16];

  // Temp + humidity at top right (like home screen).
  g.setFont(u8g2_font_5x8_tr);
  if (sensors.env().ok) {
    snprintf(tbuf, sizeof(tbuf), "%.0fC %.0f%%", sensors.env().tempC, sensors.env().hum);
  } else {
    snprintf(tbuf, sizeof(tbuf), "-- --");
  }
  g.drawStr(127 - g.getStrWidth(tbuf), 9, tbuf);

  drawBar("TIMER");

  if (timer.state == TimerState::IDLE) {
    if (timer_expiry_pending()) {
      g.setFont(u8g2_font_logisoso16_tf);
      g.drawStr((128 - g.getStrWidth("DONE")) / 2, 39, "DONE");
    } else {
      snprintf(tbuf, sizeof(tbuf), "no timer");
      g.setFont(u8g2_font_6x10_tr);
      g.drawStr((128 - g.getStrWidth(tbuf)) / 2, 38, tbuf);
    }
    drawHint("btn:start");
  } else if (timer.state == TimerState::SETUP) {
    uint32_t total_sec = rem / 1000;
    int h = (total_sec / 3600) % 100;
    int m = (total_sec / 60) % 60;
    int s = total_sec % 60;
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", h, m, s);
    g.setFont(u8g2_font_logisoso16_tf);
    g.drawStr((128 - g.getStrWidth(tbuf)) / 2, 39, tbuf);
    drawHint("rot:adjust  btn:start");
  } else {
    // Running or paused — very large countdown
    uint32_t total_sec = rem / 1000;
    int h = (total_sec / 3600) % 100;
    int m = (total_sec / 60) % 60;
    int s = total_sec % 60;
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d:%02d", h, m, s);
    g.setFont(u8g2_font_logisoso16_tf);
    g.drawStr((128 - g.getStrWidth(tbuf)) / 2, 39, tbuf);
    if (timer.state == TimerState::PAUSED) {
      g.setFont(u8g2_font_5x8_tr);
      g.drawStr((128 - g.getStrWidth("PAUSED")) / 2, 48, "PAUSED");
    }
    drawHint("btn:pause res");
  }
}

// --- Pet face -------------------------------------------------------------
// Head: ellipse centered (64,34) r 21x13 with two filled triangle ears.
// Eyes at y=32, centers x=56/72 (shifted by gaze). u8g2 arc angles are
// 1/256-circle units: 0=east, 64=north, 128=west, 192=south (CCW).

void Display::drawFace(const Pet& pet, uint32_t now) {
  U8G2& g = u8g2_;
  const Mood m = pet.mood();
  const int gazeOff = (pet.gaze() == Gaze::LEFT ? -2 : pet.gaze() == Gaze::RIGHT ? 2 : 0);

  g.setDrawColor(1);
  g.drawEllipse(64, 34, 21, 13);
  g.drawTriangle(48, 25, 42, 11, 58, 20);  // left ear (filled)
  g.drawTriangle(80, 25, 86, 11, 70, 20);  // right ear

  const int ey = 32;
  const int lx = 56 + gazeOff;
  const int rx = 72 + gazeOff;

  if (pet.blinking(now)) {
    g.drawLine(lx - 4, ey, lx + 4, ey);
    g.drawLine(rx - 4, ey, rx + 4, ey);
  } else {
    switch (m) {
      case Mood::HAPPY:
        g.drawArc(lx, ey + 2, 5, 14, 114);   // "^" happy eyes
        g.drawArc(rx, ey + 2, 5, 14, 114);
        break;
      case Mood::SLEEPY:
        g.drawDisc(lx, ey, 4);
        g.drawDisc(rx, ey, 4);
        g.setDrawColor(0);
        g.drawBox(lx - 5, ey + 1, 10, 4);  // clear lower half -> droopy
        g.drawBox(rx - 5, ey + 1, 10, 4);
        g.setDrawColor(1);
        break;
      case Mood::ALERT:
        g.drawCircle(lx, ey, 6);            // wide eyes
        g.drawCircle(rx, ey, 6);
        g.drawDisc(lx, ey, 2);              // pupils
        g.drawDisc(rx, ey, 2);
        break;
      case Mood::PARTY:                       // wide open, no blink (handled in blinking())
        g.drawCircle(lx, ey, 6);
        g.drawCircle(rx, ey, 6);
        g.drawDisc(lx, ey, 2);
        g.drawDisc(rx, ey, 2);
        break;
      default:  // IDLE, HOT, COLD
        g.drawDisc(lx, ey, 4);
        g.drawDisc(rx, ey, 4);
        g.setDrawColor(0);
        g.drawPixel(lx + 1, ey - 2);        // glint
        g.drawPixel(rx + 1, ey - 2);
        g.setDrawColor(1);
        break;
    }
  }

  // Mouth.
  switch (m) {
    case Mood::HAPPY:  g.drawArc(64, 39, 6, 142, 242); break;  // big smile
    case Mood::PARTY:  g.drawArc(64, 38, 7, 142, 242); break; // big party smile
    case Mood::IDLE:   g.drawArc(64, 39, 5, 142, 242); break;  // small smile
    case Mood::ALERT:  g.drawDisc(64, 42, 5); break;       // wide open scream
    case Mood::SLEEPY: g.drawLine(61, 41, 67, 41); break;
    case Mood::COLD:   g.drawArc(64, 43, 5, 14, 114); break;   // frown
    case Mood::HOT:    g.drawCircle(64, 41, 3); break;         // panting
  }

  // Mood accessories.
  if (m == Mood::HAPPY) {
    drawHeart(44, 15);
    drawHeart(80, 15);
  } else if (m == Mood::HOT) {
    g.drawDisc(92, 22, 2);  // sweat drop
  } else if (m == Mood::ALERT) {
    // Left paw — palm triangle + 3 fingers grabbing face edge.
    g.drawTriangle(43, 26, 37, 30, 39, 36);
    g.drawLine(43, 20, 43, 26);
    g.drawLine(43, 28, 43, 34);
    g.drawLine(43, 36, 43, 42);
    // Right paw — mirror.
    g.drawTriangle(85, 26, 91, 30, 89, 36);
    g.drawLine(85, 20, 85, 26);
    g.drawLine(85, 28, 85, 34);
    g.drawLine(85, 36, 85, 42);
  } else if (m == Mood::PARTY) {
    drawStar(35, 18);
    drawStar(90, 20);
    drawStar(40, 30);
    drawStar(85, 35);
    drawStar(64, 14);
  }
}

void Display::drawHeart(int x, int y) {
  U8G2& g = u8g2_;
  g.setDrawColor(1);
  g.drawPixel(x + 1, y);
  g.drawPixel(x + 3, y);
  g.drawBox(x, y + 1, 5, 1);
  g.drawBox(x + 1, y + 2, 3, 1);
  g.drawPixel(x + 2, y + 3);
}
void Display::drawStar(int x, int y) {
  U8G2& g = u8g2_;
  g.setDrawColor(1);
  g.drawLine(x - 2, y, x + 2, y);   // horizontal bar
  g.drawLine(x, y - 2, x, y + 2);    // vertical bar
}

void Display::drawNotifyPanel(const char* title, const char* body) {
  U8G2& g = u8g2_;
  // Inverted panel over the content area.
  g.setDrawColor(1);
  g.drawBox(6, 14, 116, 38);
  g.setDrawColor(0);
  g.setFont(u8g2_font_7x13B_tr);
  g.drawStr((128 - g.getStrWidth(title)) / 2, 28, title);

  g.setFont(u8g2_font_5x8_tr);
  size_t len = strlen(body);
  if (len <= 17) {
    g.drawStr((128 - g.getStrWidth(body)) / 2, 42, body);
  } else {
    // Wrap at a space near the middle.
    int cut = 0;
    for (int i = (int)len; i > 8 && i < 26; i--) {
      if (body[i] == ' ') { cut = i; break; }
    }
    char l1[24];
    snprintf(l1, sizeof(l1), "%.*s", cut ? cut : 17, body);
    g.drawStr((128 - g.getStrWidth(l1)) / 2, 40, l1);
    const char* l2 = cut ? body + cut + 1 : body + 17;
    g.drawStr((128 - g.getStrWidth(l2)) / 2, 50, l2);
  }
}
