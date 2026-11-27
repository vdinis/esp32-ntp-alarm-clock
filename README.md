# ESP32 NTP Smart Alarm Clock

A non-blocking, NTP-synchronized digital alarm clock built on the **ESP32**, featuring an I2C SSD1306 OLED display, automatic Daylight Saving Time (DST) handling, and a finite state machine (FSM) user interface. Designed and validated in **Wokwi**.

> **Live Simulation:** [Run this project directly in Wokwi](https://wokwi.com/projects/476218290617884673)

![Circuit Simulation](docs/circuit-simulation.png)

---

## Key Features

- **NTP Time Synchronization:** Fetches network time via `pool.ntp.org` with POSIX timezone rules (`WET0WEST,M3.5.0/1,M10.5.0`) for automatic DST transitions in Western Europe.
- **Finite State Machine (FSM):** Cleanly separates system behavior across four explicit states (`CLOCK`, `SET_HOUR`, `SET_MINUTE`, `RINGING`).
- **Non-Blocking Architecture:** Uses `millis()`-based scheduling for button debouncing, UI refresh rate limiting (20 Hz), and audio/visual alarm cadence—no blocking `delay()` calls in the main loop.
- **Multi-Function Input Handling:** Distinguishes between short press and long press (1 s) on the mode button using internal pull-up resistors (`INPUT_PULLUP`).
- **Audio-Visual Alarm Feedback:** Alternates between 1000 Hz / 1500 Hz tones and OLED display inversion while preventing duplicate triggers within the same minute.

---

## Hardware & Pinout

| Component | Pin / Signal | ESP32 GPIO | Notes |
| :--- | :--- | :--- | :--- |
| **SSD1306 OLED (128×64)** | SDA / SCL | `GPIO 21` / `GPIO 22` | I2C address `0x3C`, powered by `3.3V` |
| **Piezo Buzzer** | Signal (+) | `GPIO 18` | Driven via `tone()` |
| **Mode Button** | Input | `GPIO 19` | Active-LOW (`INPUT_PULLUP`) |
| **Up (+) Button** | Input | `GPIO 17` | Active-LOW (`INPUT_PULLUP`) |
| **Down (-) Button** | Input | `GPIO 16` | Active-LOW (`INPUT_PULLUP`) |

---

## System Architecture

```text
                  +-------------------+
                  |       CLOCK       |<------------------------+
                  +-------------------+                         |
                     |             |                            |
        [Short Press]|             |[Time == Alarm]             |
                     v             v                            |
             +------------+   +-----------+                     |
             |  SET_HOUR  |   |  RINGING  |---[Short Press]-----+
             +------------+   +-----------+                     |
                     |                                          |
        [Short Press]|                                          |
                     v                                          |
             +------------+                                     |
             | SET_MINUTE |---[Short Press]---------------------+
             +------------+
```

### Controls

| Button | Action | Behavior |
| :--- | :--- | :--- |
| **Mode** | Short Press | Cycles `CLOCK` → `SET_HOUR` → `SET_MINUTE` → `CLOCK`; wakes display if off; silences alarm when ringing |
| **Mode** | Long Press (≥ 1 s) | Toggles OLED display on/off with audible confirmation beep |
| **Up / Down** | Press / Hold | Increments or decrements alarm hours/minutes while in configuration mode |

---

## Getting Started

### Option 1: Wokwi Simulator (Recommended)
1. Open the [Wokwi simulation link](https://wokwi.com/projects/476218290617884673).
2. Click the green **Start Simulation** button.
3. Wait for the virtual ESP32 to connect to `Wokwi-GUEST` and synchronize time via NTP.

### Option 2: Physical Hardware (Arduino IDE / PlatformIO)
1. Install the required libraries:
   - `Adafruit GFX Library`
   - `Adafruit SSD1306`
2. Update `WIFI_SSID`, `WIFI_PASSWORD`, and `TIMEZONE_RULE` in `sketch.ino`.
3. Wire the components according to the pinout table and flash the board.

---

## Planned Improvements

- **Persistent Storage:** Save alarm settings to ESP32 NVS (`Preferences`) to survive power cycles.
- **Offline Fallback:** Integrate an external I2C RTC module (e.g., DS3231) to maintain accurate time without Wi-Fi connectivity.
- **Low-Power Optimization:** Implement hardware interrupts and ESP32 Light/Deep Sleep modes for battery-powered operation.