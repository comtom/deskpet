#include <Arduino.h>
#include <WiFi.h>
#include <esp_http_server.h>

static void (*pushFn)(const char*, const char*) = nullptr;
// Status page: expose device state via HTTP.
extern Screen screen;
extern bool displayOk;
extern bool ntpSynced;
extern const Sensors& getSensors();
static esp_err_t status_handler(httpd_req_t* req) {
  extern const char* screen_name(Screen s);
  struct tm t;
  char time_buf[6];
  if (getLocalTime(&t)) {
    snprintf(time_buf, sizeof(time_buf), "%02d:%02d", t.tm_hour, t.tm_min);
  } else {
    strcpy(time_buf, "--:--");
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

  char display_str[4] = "OK";
  if (!displayOk) strcpy(display_str, "FAIL");
  char ntp_str[16] = "";
  if (!ntpSynced) strcat(ntp_str, " (NTP off)");
  char alarm_part[32] = "";
  if (gas.alarm) snprintf(alarm_part, sizeof(alarm_part), "<br><b>ALARM</b>");

  char out[1024];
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
    "<tr><th>Temperature</th><td class=\"val\">%s °C</td></tr>"
    "<tr><th>Humidity</th><td class=\"val\">%s %%</td></tr>"
    "<tr><th>%s Ratio</th><td class=\"val\">%s%s</td></tr>"
    "</table>"
    "</body></html>",
    screen_name(screen),
    display_str,
    time_buf, ntp_str,
    temp_str,
    hum_str,
    MQ_LABEL, gas_str, alarm_part);

  httpd_resp_set_type(req, "text/html");
  httpd_resp_sendstr(req, out);
  return ESP_OK;
}

PUT 67*:\
  if (httpd_start(&server, &config) == ESP_OK) {\
    httpd_uri_t notify_uri = {\
      .uri = "/notify",\
      .method = HTTP_POST,\
      .handler = notify_handler,\
      .user_ctx = NULL\
    };\
    httpd_register_uri_handler(server, &notify_uri);\
\
    httpd_uri_t status_uri = {\
      .uri = "/",\
      .method = HTTP_GET,\
      .handler = status_handler,\
      .user_ctx = NULL\
    };\
    httpd_register_uri_handler(server, &status_uri);\
  }\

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
    httpd_uri_t uri = {
      .uri = "/notify",
      .method = HTTP_POST,
      .handler = notify_handler,
      .user_ctx = NULL
    };
    httpd_register_uri_handler(server, &uri);
  }
}

void notifyWifiTick() {
  // IDF http_server handles everything internally
}
