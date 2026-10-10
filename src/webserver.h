#pragma once

// Initialize HTTP server on port 8080 with routes:
//   GET  /        → status page (HTML)
//   POST /notify  → push notification (JSON body)
//   GET  /timer   → timer state (JSON)
//   POST /timer?n=N → start timer (1-7200s)
void webserver_begin();

// Called once per loop; IDF http_server handles internally.
void webserver_tick();

// Called by main loop after webserver_tick() to check if timer POST requested screen switch.
bool webserver_timer_switch_requested();
