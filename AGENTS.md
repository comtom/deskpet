# DeskPet — ESP32 Agent Guide

## Build & Flash

```sh
pio run                    # compile
pio run -t upload          # flash
pio device monitor         # serial @115200
```

Board: `esp32dev` (WROOM-32 / ESP-12F). Framework: Arduino.

## Architecture

Static globals in `main.cpp`: `Display`, `Pet`, `Inputs`, `Sensors`, `Notify`. No heap allocation after boot. Loop runs ~25 fps with `delay(40)`.

Each module follows `begin()` + `update(now)` pattern. ISR handles encoder quadrature; everything else is polled in loop.

**WiFi HTTP server runs continuously on port 8080.** Accepts `POST /notify` with JSON body `{"title":"...","body":"..."}`. Messages are queued into the Notify overlay and displayed for 5 seconds. The IDF http_server task runs on core 1 with 16 KB stack.

### Remote Notifications

```sh
curl -X POST http://192.168.3.2:8080/notify --data '{"title":"Alert","body":"MQ threshold exceeded"}'
```

Curl returns `OK` on success. Title max 19 chars, body max 47 chars (null-terminated). Truncated silently if longer.

### Countdown Timer

Set a timer remotely (1–7200 seconds = 2 hours max):

```sh
# Start a 5-minute timer
curl -X POST http://192.168.3.2:8080/timer?n=300

# Check current state
curl http://192.168.3.2:8080/timer
# {"state":"running","remaining":245}
```

Returns `OK` on success, `ERR n must be 1-7200` on invalid input. GET returns JSON with state (`idle`/`running`/`paused`/`setup`) and remaining seconds.
A valid POST switches the device to the dedicated TIMER screen automatically.

### Device Controls (TIMER screen)
- **Encoder rotation** — adjust timer duration in 1-minute steps (0–2h). Only active during SETUP mode.
- **Short press** — enter SETUP, confirm+start timer, or toggle pause/resume.
- **Long press** — cancel setup, or clear running/paused timer and go home.
Timer expiry flashes the LED for 30s.

### WiFi Configuration

SSID and password are in `config.h`. NTP syncs at boot; WiFi stays connected for the HTTP server.

## Pin Map (src/config.h)

| Peripheral | GPIO | Notes |
|---|---|---|
| OLED I2C SDA | 21 | auto-retries 0x3D |
| OLED I2C SCL | 22 | |
| DHT11 DATA | 4 | ~5k pullup to 3V3 |
| MQ A0 (analog) | **34** | ADC1 only (GPIO32-39) |
| MQ D0 (digital) | 5 | not used for alarms |
| Encoder CLK | 18 | RISING interrupt |
| Encoder DT | 19 | INPUT_PULLUP |
| Encoder SW | 15 | to GND, internal pullup |
| BOOT button | 0 | INPUT_PULLUP |
| User LED | 2 | active-high on this board |

**MQ A0 must use ADC1 pins (GPIO32-39).** Using non-ADC1 pins causes silent failure.

**BOOT button (GPIO0)** triggers the same action as encoder SW in main.cpp. Don't add separate behavior — both buttons route through the same `InputEvent::BTN_SHORT`/`BTN_LONG` path.
**All GPIOs are 3.3V.** MQ module at 5V needs voltage divider on D0 and possibly A0.

## Code Conventions

- **No virtual functions, no RTTI, no exceptions.** All classes use static dispatch.
- **No `new`/`malloc`.** All state is static globals or stack-local arrays.
- **Time everywhere uses `uint32_t now = millis()`.** Pass it through; never call `millis()` inside helper functions (breaks testability, causes stale values).
- **ISR lives in anonymous namespace**, marked `IRAM_ATTR`, reads pins via `digitalRead()`, writes to `volatile` globals.
- **Config.h has every tunable.** Don't hardcode thresholds in source files — put them in config.h with a comment.
- **Screen enum** in `display.h`: `HOME, ENV, GAS, INFO`. Cycle with encoder.
- **Mood enum** in `pet.h`: `IDLE, HAPPY, SLEEPY, HOT, COLD, ALERT`. Priority: ALERT > HOT/COLD > SLEEPY > IDLE. HAPPY is transient (overridden by ambient).

## Common Gotchas

**MQ at 5V:** if MQ module is powered at 5V, A0 and D0 outputs can exceed 3.3V. Use a 1k/2k voltage divider on both analog and digital lines to protect GPIOs.
1. **DHT11 needs 1-2 s between reads.** Reading faster causes garbage or hangs. `DHT_INTERVAL_MS = 3000`.
2. **MQ heater needs 60s warmup.** Don't baseline until `gas_.warming == false`.
3. **OLED may not be at 0x3C.** Display::begin() retries 0x3D and prints to serial if both fail. Always check `displayOk` before rendering.
4. **I2C pins are fixed** (21/22). Don't change them without updating U8g2 constructor in display.h.
5. **ENC_DT is INPUT_PULLUP, not external pullup.** The encoder relies on internal pullups for clean idle state.
6. **ADC1 only for analog reads.** GPIO0-35 (non-32..39) are not ADC1 channels — `analogRead()` will return garbage or crash.
7. **ISR must be fast.** No `Serial.print`, no floating point, no delays in ISR code.

## Testing

- Serial monitor at 115200 shows boot banner, DHT errors, MQ warmup progress, alarm transitions, and periodic heartbeat (every 10 s).
- Encoder button on ENV screen forces immediate DHT read. On GAS screen re-baselines MQ.
- BOOT button triggers the same action as encoder SW (defined in main.cpp switch).
