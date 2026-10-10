# DeskPet

A VoCat-style desktop pet for the parts you already have: an ESP32 (ESP-WROOM-32 /
ESP-12F devkit) drives a 128x64 I2C OLED that shows a little cat face. It reacts to
a rotary encoder + button, reads a DHT11 and a Flying Fish MQ gas module, and pops
on-screen notifications the way the ESP-VoCat demos do (emote + message panel).

No Wi-Fi, no cloud: everything runs on-device so you can validate the hardware
loop before adding connectivity.

## Features

- **Pet face** — cat head with eyes that blink, drift their gaze, and change mood:
  idle / happy (poked) / sleepy (5 min idle) / hot (>30 C) / cold (<16 C) / alert (gas alarm).
- **5 screens** on the OLED, cycled with the encoder:
  | Screen | Content | Button action |
  |---|---|---|
  | WEATHER | big temp / humidity values | force an immediate DHT11 read |
  | GAS | live bar vs baseline, raw/base values, OK/ALARM | re-baseline to current air |
  | INFO | uptime, free heap, flash size | — |
  | TIMER | countdown display (idle / setup / running / paused) | see Timer controls below |
- **HOME screen** — live clock (HH:MM), pet face, temperature + humidity readout (Celsius only)
- **Notifications** — queued title+body panels (VoCat-style): boot banner, MQ
  warmup done, gas alarm start/clear, DHT error/recovery, poke/baseline actions.
- **MQ handling** — 60 s heater warmup with progress bar, automatic baseline
  capture, median-of-8 filtering, analog ratio alarm with hysteresis and
  configurable time debounce (prevents false triggers).
- **Web server** - status page with live sensor values, pet mood, and alarm state (optional, Wi-Fi only)
- **Timer** — 1–7200 s countdown, controllable via HTTP or on-device. Start from the web or press the encoder button on the TIMER screen; pause/resume with a short press; cancel/clear with a long press. Encoder rotation adjusts duration in SETUP mode (1 min steps). Timer expiry flashes the LED for 30 s.

### Timer HTTP API

```sh
# Start a 5-minute timer
curl -X POST http://IP_ADDRESS:8080/timer?n=300

# Check current state
curl http://IP_ADDRESS:8080/timer
# {"state":"running","remaining":245}
```

`POST /timer?n=<seconds>` — starts timer (1–7200). Returns `OK` or `ERR n must be 1-7200`.  
`GET /timer` — returns JSON: `{"state":"idle"|"running"|"paused"|"setup","remaining":<seconds>}`.

### Timer Device Controls (TIMER screen)

- **Encoder rotation** — adjust timer duration in 1-minute steps (0–2 h). Only active during SETUP mode.
- **Short press** — enter SETUP, confirm + start timer, or toggle pause/resume.
- **Long press** — cancel setup, or clear running/paused timer and go home.

## Wiring

| Peripheral | Pin | ESP32 GPIO | Notes |
|---|---|---|---|
| OLED | SDA | 21 | |
| OLED | SCL | 22 | I2C address 0x3C (auto-retries 0x3D) |
| DHT11 | DATA | 4 | add ~5 k pullup between DATA and 3V3 |
| MQ module | A0 | 34 | **ADC1 pins only** (GPIO32-39); divider if >3.3 V |
| MQ module | D0 | 5 | not used for alarms (analog ratio only); divider if module runs at 5 V |
| Encoder | CLK | 18 | |
| Encoder | DT | 19 | set `ENC_INVERT` in config.h if rotation feels reversed |
| Encoder | SW | 15 | to GND; internal pullup enabled |

Power: OLED / DHT11 / encoder VCC → **3V3**, common GND. MQ module VCC → **5V**
(the heater draws ~150-200 mA). All GNDs tied together.

> 5 V warning: ESP32 GPIOs are 3.3 V only. If your Flying Fish module is powered
> from 5 V, its D0 comparator output can swing to 5 V — put a 1 kΩ/2 kΩ voltage
> divider between D0 and GPIO5 (and check A0 stays under 3.3 V).

## Build & flash

```sh
brew install platformio          # or: pipx install platformio
pio run                          # compile
pio run -t upload                # flash (board plugged in)
pio device monitor               # serial log @115200
```

Both the WROOM-32 and ESP-12F devkits work — they're the same chip family;
`board = esp32dev` covers both. If your 12F board's USB-UART chip isn't detected,
hold BOOT while plugging in to enter download mode.

## Tests

Host-based tests compile with g++ on macOS/Linux — no ESP32 needed.

```sh
g++ -std=c++17 -o test_modules tests/test_modules.cpp && ./test_modules
```

Covers 68 cases across four modules:

| Module | Tests | What's verified |
|---|---|---|
| Timer | 20 | state machine transitions, setup/pause/resume/cancel, signed adjust arithmetic, expiry LED trigger |
| Notify | 6 | queue overflow (oldest dropped), title/body truncation, expiry tick |
| Webserver | 4 | POST /timer validation (valid, zero, too large, boundary max) |
| LED | 3 | flash window, expiry, retrigger overwrites old window |
| Screen name | 6 | all five screen enums map to correct strings, unknown returns "?" |

Build succeeds: `pio run`. Tests pass: `g++ -std=c++17 -o test_modules tests/test_modules.cpp && ./test_modules` (expect 68/68).

## Tuning

Everything lives in `src/config.h`: pins, blink/gaze timing, sleep timeout,
- hot/cold thresholds, MQ alarm ratios (`MQ_ALARM_HI`/`LO`), alarm debounce
  timeout (`ALARM_DEBOUNCE_MS`), timezone offset (`TIMEZONE_OFFSET_HRS` in hours),
  warmup time, and the UI label for your specific sensor (`MQ_LABEL`, e.g. "SMOKE" for an MQ-2).
  WiFi credentials (`WIFI_SSID`/`PASS`), NTP servers (`NTP_SERVER_1`/`2`), connection/sync timeouts,
  webserver port and stack size, per-transition notification durations, timer expiry LED flash time.

## How it works

```
loop() @ ~25 fps
 ├─ Inputs.poll()      encoder ISR (quadrature on CLK) + debounced SW button
 ├─ Sensors.update()   DHT11 every 3 s; MQ median filter @10 Hz, warmup, baseline, alarm FSM
 ├─ transition checks  push Notify items on alarm/DHT state changes
 ├─ Pet.update()       ambient mood (alarm > hot/cold > sleepy > idle) + blink/gaze timers
 └─ Display.render()   u8g2 full-page redraw; notification panel overlays the face
```

## Next steps (once the loop is validated)

- Persist the MQ baseline in NVS so it survives power cycles.
- Add a second OLED or an RGB LED strip for ambient mood lighting.
