#pragma once
// DeskPet — pin map & tunables (ESP32 / ESP-WROOM-32 devkit)

// I2C OLED (SSD1306 128x64)
#define OLED_SDA      21
#define OLED_SCL      22
#define OLED_I2C_ADDR 0x3C  // firmware also retries 0x3D

// DHT11 temperature/humidity (single data pin; add ~5k pullup to 3V3)
#define DHT_PIN           4
#define DHT_INTERVAL_MS   3000u
#define DHT_TEMP_OFFSET_C   -2.0f

// Flying Fish MQ gas module
// NOTE: analogRead needs ADC1 pins only (GPIO32-39).
#define MQ_A0         34
#define MQ_D0         5     // not used for alarms (analog ratio only); divider if module runs at 5V
#define MQ_ACTIVE_LOW true  // most modules: LOW = gas present
#define MQ_WARMUP_MS  60000u  // heater stabilization before baseline is valid
#define MQ_LABEL      "GAS"   // UI label; set to "SMOKE"/"CO2"/... for your sensor

// Hall effect sensor (built into ESP32, no wiring) — magnet proximity
#define HALL_SAMPLES    25      // boot calibration readings (~1 s at 25 Hz)
#define HALL_TRIG       45      // |delta from baseline| to trigger; only very close magnets
#define HALL_RELEASE    25      // hysteresis: release below this delta
#define HALL_CONFIRM    3       // consecutive samples above TRIG before triggering (~120 ms)

// Rotary encoder + push buttons (encoder SW and devkit BOOT on GPIO0)
#define ENC_CLK       18
#define ENC_DT        19
#define ENC_SW        15
#define BOOT_BTN_PIN  0       // devkit BOOT button; EN is a reset pin, not a GPIO
#define USER_LED_PIN      2       // blue LED on most devkits; pulses per input event
#define USER_LED_ACTIVE_LOW false // this board's blue LED is active-high
#define USER_LED_FLASH_MS 300u
#define ENC_INVERT    false   // true if rotation feels reversed
#define BTN_LONG_MS   800u

// Pet behavior
#define BLINK_MIN_MS    2500u
#define BLINK_MAX_MS    6000u
#define BLINK_DUR_MS    150u
#define GAZE_MIN_MS     4000u
#define GAZE_MAX_MS     9000u
#define POKE_HAPPY_MS   2500u
#define PARTY_DUR_MS    60000u  // 1 min party celebration on timer expiry
#define SLEEP_AFTER_MS  300000u  // 5 min without input -> sleepy
#define HOT_TEMP_C      24.0f
#define COLD_TEMP_C     21.0f

// MQ alarm thresholds (ratio of filtered reading to baseline)
#define MQ_ALARM_HI 2.00f
#define MQ_ALARM_LO 1.40f  // hysteresis so the alarm doesn't flap
#define ALARM_DEBOUNCE_MS 30000u  // ratio must persist this long before alarming
// Timezone offset from UTC in hours (adjust for your location)
#define TIMEZONE_OFFSET_HRS   2

// UI
#define FPS_DELAY_MS 40u  // ~25 fps full-screen redraws over I2C
#define HEARTBEAT_MS 10000u  // serial status line every 10 s (bring-up aid)

// WiFi credentials (change for your network)
#define WIFI_SSID       "BoraBora"
#define WIFI_PASS       "6patas3snorkels"

// NTP configuration
#define NTP_SERVER_1    "pool.ntp.org"
#define NTP_SERVER_2    "time.nist.gov"
#define NTP_SYNC_TIMEOUT_MS 5000u   // max wait for time sync after configTime()
#define WIFI_CONNECT_TIMEOUT_MS 10000u  // max wait for WiFi connection

// Web server (HTTP on port 8080)
#define WEBSERVER_PORT          8080
#define WEBSERVER_STACK_SIZE    16384
#define WEBSERVER_MAX_SOCKETS   4

// Notification durations (ms) — override defaults for specific transitions
#define NOTIFY_BOOT_MS          5000u
#define NOTIFY_WARMUP_MS        4000u
#define NOTIFY_GAS_READY_MS     4000u
#define NOTIFY_GAS_ALARM_MS     6000u
#define NOTIFY_GAS_CLEARED_MS   4000u
#define NOTIFY_DHT_ERROR_MS     6000u
#define NOTIFY_DHT_OK_MS        3000u
#define NOTIFY_WEATHER_READ_MS  2500u
#define NOTIFY_BASELINE_MS      3000u
#define NOTIFY_HOME_MS          2000u

// Timer expiry LED flash duration
#define TIMER_EXPIRY_LED_MS     30000u
