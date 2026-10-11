#include <WiFi.h>
#include <esp_http_server.h>
#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "pet.h"
#include "timer.h"
#include "sensors.h"
#include "notify.h"

// Extern references to main module state (these are globals in main.cpp).
extern Screen screen;
extern bool displayOk;
extern bool ntpSynced;
extern bool timeFallback;

// Timer POST result — set by handler, read by main loop to decide screen switch.
static bool webserver_timer_switch = false;

// Forward declarations for request handlers
static esp_err_t status_handler(httpd_req_t* req);
static esp_err_t timer_post_handler(httpd_req_t* req);
static esp_err_t timer_get_handler(httpd_req_t* req);
static esp_err_t notify_handler(httpd_req_t* req);
static esp_err_t pet_post_handler(httpd_req_t* req);

// Build HTML for the status page from current state.
static void build_status_html(char* out, size_t out_size) {
    const char* screen_str = screen_name(screen);
    char display_str[5] = "OK";
    if (!displayOk) strcpy(display_str, "FAIL");

    // Get time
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

    auto& s = sensors;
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

    char ntp_str[16] = "";
    if (!ntpSynced && !timeFallback) strcat(ntp_str, " (NTP off)");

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

    char settings_html[2048];
    int si = 0;
    for (int i = 0; i < nsettings; i += 2) {
        si += snprintf(settings_html + si, sizeof(settings_html) - si,
            "<tr><th>%s</th><td class=\"val\">%s</td></tr>\n",
            settings[i], settings[i + 1]);
    }

    int n = snprintf(out, out_size,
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
        screen_str, display_str, time_buf, ntp_str,
        mood_str, wifi_status, temp_str, hum_str,
        MQ_LABEL, gas_str, alarm_part, settings_html);
    (void)n;
}

static esp_err_t status_handler(httpd_req_t* req) {
    char out[4096];
    build_status_html(out, sizeof(out));
    httpd_resp_set_type(req, "text/html");
    httpd_resp_sendstr(req, out);
    return ESP_OK;
}

static esp_err_t timer_post_handler(httpd_req_t* req) {
    const char* q = strchr(req->uri, '?');
    int seconds = 0;
    if (q) {
        const char* nStart = strstr(q, "n=");
        if (nStart) seconds = atoi(nStart + 2);
    }

    if (seconds < 1 || seconds > 7200) {
        httpd_resp_sendstr(req, "ERR n must be 1-7200");
        return ESP_FAIL;
    }

    if (timer_start(seconds)) {
        webserver_timer_switch = true;
        httpd_resp_set_type(req, "text/plain");
        httpd_resp_sendstr(req, "OK");
        return ESP_OK;
    }

    httpd_resp_sendstr(req, "ERR timer_start failed");
    return ESP_FAIL;
}

static esp_err_t timer_get_handler(httpd_req_t* req) {
    char out[256];
    const char* state_str = "idle";
    switch (timer_get_state()) {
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

static esp_err_t notify_handler(httpd_req_t* req) {
    char buf[512];
    memset(buf, 0, sizeof(buf));
    httpd_req_recv(req, buf, sizeof(buf) - 1);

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

    notify_push(title, body);

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "OK");
    return ESP_OK;
}
static esp_err_t pet_post_handler(httpd_req_t* req) {
    const char* q = strchr(req->uri, '?');
    char action[16];
    memset(action, 0, sizeof(action));

    if (q) {
        const char* aStart = strstr(q, "action=");
        if (aStart) {
            aStart += 7;
            const char* aEnd = strchr(aStart, '&');
            if (!aEnd) aEnd = strchr(aStart, '\0');
            size_t len = aEnd - aStart;
            if (len >= sizeof(action)) len = sizeof(action) - 1;
            strncpy(action, aStart, len);
        }
    }

    if (strcmp(action, "poke") == 0) {
        pet.poke(millis());
    } else if (strcmp(action, "tickle") == 0) {
        pet.tickle(millis());
    } else if (strcmp(action, "scare") == 0) {
        pet.scare(millis());
    } else {
        char out[128];
        snprintf(out, sizeof(out), "{\"ok\":false,\"error\":\"unknown action\",\"valid\":[\"poke\",\"tickle\",\"scare\"]}");
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, out);
        return ESP_FAIL;
    }

    char out[64];
    snprintf(out, sizeof(out), "{\"ok\":true,\"action\":\"%s\"}", action);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, out);
    return ESP_OK;
}

void webserver_begin() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = WEBSERVER_PORT;
    config.stack_size = WEBSERVER_STACK_SIZE;
    config.max_open_sockets = WEBSERVER_MAX_SOCKETS;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 2;
    config.send_wait_timeout = 2;
    config.core_id = 1;

    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t notify_uri = {
            .uri = "/notify", .method = HTTP_POST,
            .handler = notify_handler, .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &notify_uri);

        httpd_uri_t status_uri = {
            .uri = "/", .method = HTTP_GET,
            .handler = status_handler, .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &status_uri);

        httpd_uri_t timer_post_uri = {
            .uri = "/timer", .method = HTTP_POST,
            .handler = timer_post_handler, .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &timer_post_uri);

        httpd_uri_t timer_get_uri = {
            .uri = "/timer", .method = HTTP_GET,
            .handler = timer_get_handler, .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &timer_get_uri);
        httpd_uri_t pet_uri = {
            .uri = "/pet", .method = HTTP_POST,
            .handler = pet_post_handler, .user_ctx = NULL
        };
        httpd_register_uri_handler(server, &pet_uri);
    }
}

void webserver_tick() {
    // IDF http_server handles everything internally
}

bool webserver_timer_switch_requested() {
    bool result = webserver_timer_switch;
    webserver_timer_switch = false;
    return result;
}
