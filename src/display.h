#pragma once
#include <Arduino.h>
#include "config.h"
#include <U8g2lib.h>
#include "pet.h"
#include "sensors.h"
#include "notify.h"

enum class Screen : uint8_t { HOME, ENV, GAS, INFO, TIMER };
constexpr uint8_t SCREEN_COUNT = 5;
const char* screen_name(Screen s);

// 128x64 SSD1306 over I2C (u8g2). Layout: top status bar (y 0-12), content
// area (y 13-52), bottom hint line (y 53-63). Notifications draw as an
// inverted panel over the content area, VoCat-style.
class Display {
 public:
  // Returns false if no OLED was found at either I2C address.
  bool begin();
  void render(Screen s, const Pet& pet, const Sensors& sensors, const Notify& notify, uint32_t now);

 private:
  U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2_{U8G2_R0, U8X8_PIN_NONE, OLED_SCL, OLED_SDA};

  void drawHome(const Pet& pet, const Sensors& sensors, uint32_t now);
  void drawEnv(const Sensors& sensors);
  void drawGas(const Sensors& sensors, uint32_t now);
  void drawInfo(uint32_t now);
  void drawTimer(uint32_t now, const Sensors& sensors);
  void drawBar(const char* title);
  void drawTime(const char* title);
  void drawHint(const char* text);
  void drawFace(const Pet& pet, uint32_t now);
  void drawHeart(int x, int y);
  void drawStar(int x, int y);
  void drawNotifyPanel(const char* title, const char* body);
};
