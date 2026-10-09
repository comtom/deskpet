#include <esp_http_server.h>
#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "display.h"
#include "pet.h"
#include "timer.h"

static void (*pushFn)(const char*, const char*) = nullptr;
// Status page: expose device state via HTTP.
extern Screen screen;
extern bool displayOk;
extern bool ntpSynced;
extern const Sensors& getSensors();
extern const char* pet_mood_name(Mood m);
extern Pet pet;
static esp_err_t notify_handler(httpd_req_t* req);
static esp_err_t status_handler(httpd_req_t* req) {
  extern const char* screen_name(Screen s);
  extern bool ntpSynced;
  struct tm t;
  char time_buf[6];
  if (getLocalTime(&t)) {
    snprintf(time_buf, sizeof(time_buf), "%02d:%02d", t.tm_hour, t.tm_min);
    ntpSynced = true;
  } else {
    time_t now = time(nullptr);
    if (now > 0) {
      struct tm lt;
      localtime_r(&now, &lt);
      snprintf(time_buf, sizeof(time_buf), "%02d:%02d", lt.tm_hour, lt.tm_min);
      ntpSynced = true;
    } else {
      strcpy(time_buf, "--:--");
    }
  }

  auto& s = getSensors();
  const auto& env = s.env();
  const auto& gas = s.gas();

  char temp_str[8] = "--.-";
  if (!isnan(env.tempC)) snprintf(temp_str, sizeof(temp_str), "%3.1f", env.tempC);

  char hum_str[6] = "--";
  if (!isnan(env.hum)) snprintf(hum_str, sizeof(hum_str), "%2.0f", env.hum);

  char gas_str[8] = "----";
  if (gas.baseline > 0) {
    float ratio = (float)gas.raw / (float)gas.baseline;
    snprintf(gas_str, sizeof(gas_str), "%3.2fx", ratio);
  } else {
    strcpy(gas_str, "warm");
  }

  char display_str[5] = "OK";
  if (!displayOk) strcpy(display_str, "FAIL");
  char ntp_str[16] = "";
  if (!ntpSynced) strcat(ntp_str, " (NTP off)");
  char alarm_part[32] = "";
  if (gas.alarm) snprintf(alarm_part, sizeof(alarm_part), "<br><b>ALARM</b>");

  const char* wifi_status = "--";
  switch (WiFi.status()) {
    case WL_CONNECTED:     wifi_status = "Connected"; break;
    case WL_CONNECT_FAILED: wifi_status = "Failed"; break;
    case WL_IDLE_STATUS:   wifi_status = "Idle"; break;
    default:               wifi_status = "Unknown"; break;
  }

  char mood_str[16];
  snprintf(mood_str, sizeof(mood_str), "%s", pet_mood_name(pet.mood()));

  // Settings rows (non-pin config.h defines)
  const char* settings[] = {
    "DHT_INTERVAL_MS", "3000u",
    "DHT_TEMP_OFFSET_C", "-2.0f",
    "MQ_ACTIVE_LOW", "true",
    "MQ_WARMUP_MS", "60000u",
    "HALL_SAMPLES", "25",
    "HALL_TRIG", "45",
    "HALL_RELEASE", "25",
    "HALL_CONFIRM", "3",
    "USER_LED_ACTIVE_LOW", "false",
    "USER_LED_FLASH_MS", "300u",
    "ENC_INVERT", "false",
    "BTN_LONG_MS", "800u",
    "BLINK_MIN_MS", "2500u",
    "BLINK_MAX_MS", "6000u",
    "BLINK_DUR_MS", "150u",
    "GAZE_MIN_MS", "4000u",
    "GAZE_MAX_MS", "9000u",
    "POKE_HAPPY_MS", "2500u",
    "SLEEP_AFTER_MS", "300000u",
    "HOT_TEMP_C", "30.0f",
    "COLD_TEMP_C", "16.0f",
    "MQ_ALARM_HI", "2.00f",
    "MQ_ALARM_LO", "1.40f",
    "ALARM_DEBOUNCE_MS", "30000u",
    "TIMEZONE_OFFSET_HRS", "2",
    "FPS_DELAY_MS", "40u",
    "HEARTBEAT_MS", "10000u"
  };
  int nsettings = sizeof(settings) / sizeof(settings[0]);

  // Build settings rows
  char settings_html[2048];
  int si = 0;
  for (int i = 0; i < nsettings; i += 2) {
    si += snprintf(settings_html + si, sizeof(settings_html) - si,
      "<tr><th>%s</th><td class=\"val\">%s</td></tr>\n",
      settings[i], settings[i + 1]);
  }

  // Build combined output
  char out[4096];
  int n = snprintf(out, sizeof(out),
    "<!DOCTYPE html><html><head>"
    "<meta charset=\"utf-8\">"
    "<title>DeskPet Status</title>"
    "<style>"
    "body{font-family:sans-serif;margin:2em;background:#f5f5f5}"
    "h1{font-size:1.4em;color:#333}"
    "table{border-collapse:collapse;width:100%%;max-width:400px;background:#fff;box-shadow:0 1px 3px rgba(0,0,0,.1)}"
    "th,td{padding:8px 12px;text-align:left;border-bottom:1px solid #eee}"
    "th{background:#fafafa;font-weight:600;color:#555;width:40%%}"
    ".val{font-family:monospace;font-size:1.1em;color:#222}"
    "</style></head><body>"
    "<h1>DeskPet</h1>"
    "<table>"
    "<tr><th>Screen</th><td class=\"val\">%s</td></tr>"
    "<tr><th>Display</th><td class=\"val\">%s</td></tr>"
    "<tr><th>Time</th><td class=\"val\">%s%s</td></tr>"
    "<tr><th>Mood</th><td class=\"val\">%s</td></tr>"
    "<tr><th>WiFi</th><td class=\"val\">%s</td></tr>"
    "<tr><th>Temperature</th><td class=\"val\">%s °C</td></tr>"
    "<tr><th>Humidity</th><td class=\"val\">%s %%</td></tr>"
    "<tr><th>%s Ratio</th><td class=\"val\">%s%s</td></tr>"
    "</table>"
    "<br><details><summary>Settings</summary>"
    "<table>%s"
    "</table></details>"
    "</body></html>",
    screen_name(screen),
    display_str,
    time_buf, ntp_str,
    mood_str,
    wifi_status,
    temp_str,
    hum_str,
    MQ_LABEL, gas_str, alarm_part,
    settings_html);

  httpd_resp_set_type(req, "text/html");
  httpd_resp_sendstr(req, out);
  return ESP_OK;
}
// Timer endpoints: POST /timer?n=SECONDS, GET /timer
static esp_err_t timer_post_handler(httpd_req_t* req) {
  // Parse query string for ?n=SECONDS (no body needed)
  const char* q = strchr(req->uri, '?');
  int seconds = 0;
  if (q) {
    const char* nStart = strstr(q, "n=");
    if (nStart) {
      seconds = atoi(nStart + 2);
    }
  }

  if (seconds < 1 || seconds > 7200) {
    httpd_resp_sendstr(req, "ERR n must be 1-7200");
    return ESP_FAIL;
  }

  timer.target_ms = millis() + (uint32_t)seconds * 1000u;
  timer.remaining_ms = (uint32_t)seconds * 1000u;
  timer.state = TimerState::RUNNING;
  Serial.printf("[TIMER] set via web: %d s\n", seconds);
  screen = Screen::TIMER;

  httpd_resp_set_type(req, "text/plain");
  httpd_resp_sendstr(req, "OK");
  return ESP_OK;
}

static esp_err_t timer_get_handler(httpd_req_t* req) {
  char out[256];
  const char* state_str = "idle";
  switch (timer.state) {
    case TimerState::RUNNING: state_str = "running"; break;
    case TimerState::PAUSED:  state_str = "paused"; break;
    case TimerState::SETUP:   state_str = "setup"; break;
    default: break;
  }
  uint32_t rem = timer_remaining_secs();
  snprintf(out, sizeof(out), "{\"state\":\"%s\",\"remaining\":%lu}",
           state_str, (unsigned long)rem);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_sendstr(req, out);
  return ESP_OK;
}
void notifyWifiBegin(void (*fn)(const char*, const char*)) {
  pushFn = fn;

  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 8080;
  config.stack_size = 16384;
  config.max_open_sockets = 4;
  config.lru_purge_enable = true;
  config.recv_wait_timeout = 2;
  config.send_wait_timeout = 2;
  config.core_id = 1;

  httpd_handle_t server = NULL;
  if (httpd_start(&server, &config) == ESP_OK) {
    httpd_uri_t notify_uri = {
      .uri = "/notify",
      .method = HTTP_POST,
      .handler = notify_handler,
      .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &notify_uri);

    httpd_uri_t status_uri = {
      .uri = "/",
      .method = HTTP_GET,
      .handler = status_handler,
      .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &status_uri);
    httpd_uri_t timer_post_uri = {
      .uri = "/timer",
      .method = HTTP_POST,
      .handler = timer_post_handler,
      .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &timer_post_uri);

    httpd_uri_t timer_get_uri = {
      .uri = "/timer",
      .method = HTTP_GET,
      .handler = timer_get_handler,
      .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &timer_get_uri);
  }
}


static esp_err_t notify_handler(httpd_req_t* req) {
  // Read request body into fixed buffer
  char buf[512];
  memset(buf, 0, sizeof(buf));
  httpd_req_recv(req, buf, sizeof(buf) - 1);

  // Parse JSON manually from the body
  char title[20];
  char body[48];
  memset(title, 0, sizeof(title));
  memset(body, 0, sizeof(body));

  const char* tStart = strstr(buf, "\"title\"");
  if (tStart) {
    tStart = strchr(tStart + 7, '"');
    if (tStart) {
      tStart++;
      const char* tEnd = strchr(tStart, '"');
      if (tEnd && tEnd - tStart < (int)sizeof(title)) {
        size_t len = tEnd - tStart;
        strncpy(title, tStart, len);
        title[len] = '\0';
      }
    }
  }

  const char* bStart = strstr(buf, "\"body\"");
  if (bStart) {
    bStart = strchr(bStart + 6, '"');
    if (bStart) {
      bStart++;
      const char* bEnd = strchr(bStart, '"');
      if (bEnd && bEnd - bStart < (int)sizeof(body)) {
        size_t len = bEnd - bStart;
        strncpy(body, bStart, len);
        body[len] = '\0';
      }
    }
  }

  if (pushFn) pushFn(title, body);

  httpd_resp_set_type(req, "text/plain");
  httpd_resp_sendstr(req, "OK");
  return ESP_OK;
}


void notifyWifiTick() {
  // IDF http_server handles everything internally
}
