# EchoRoom

ESP32-based smart room monitor that tracks temperature, humidity, ambient light, relative air quality, and room occupancy in real time, with edge inference, persistent offline buffering, Firebase Realtime Database sync, Telegram alerts, and a React + Vite analytics dashboard.

## Features

- **Edge Inference Engine**:
  - Adaptive occupancy timeout (`600 s` base, `2x` during high motion activity, `2x` during night hours `22:00–06:00` WIB).
  - `light_on_empty` detection when the room is unoccupied for `> 300 s` while ambient light exceeds the calibrated lux threshold.
  - Rising-edge hysteresis alerts for temperature (`35.0 °C` set / `33.0 °C` clear) and relative air quality index (`1.50` set / `1.30` clear).
- **Resilient Firmware**:
  - Non-blocking `100 ms` PIR polling, `5 s` sensor sampling, and `60 s` cloud telemetry dispatch.
  - `120`-entry ring buffer backed by `LittleFS` (`2 hours` at `60 s` intervals) that drains oldest-first (`buffered: true`) on reconnect.
  - Exponential Wi-Fi reconnect backoff (`2 s–60 s`), NTP (`UTC+7`), Mozilla Root CA TLS verification, `ArduinoOTA`, and `30 s` hardware Task Watchdog.
- **Cloud & Alerts**:
  - Firebase Realtime Database (`POST /readings.json`, `PUT /latest.json`) with indexed `ts` rules in `cloud/database.rules.json`.
  - Telegram Bot API rising-edge alerts.
- **Web Dashboard (`dashboard/`)**:
  - Live sensor cards, 24h / 7d SVG trend charts, `7x24` WIB occupancy heatmap, customizable comfort index, and accumulated "light on while empty" duration.
- **Local Serial Monitor (`tools/`)**:
  - Browser-based live serial monitor (`tools/live_monitor.py` + `tools/monitor.html`) for calibration and diagnostics without Wi-Fi/cloud.

## Repository Structure

```text
.
├── cloud/
│   └── database.rules.json       # Firebase RTDB security & indexing rules
├── dashboard/                    # React 19 + TypeScript + Vite web dashboard
├── firmware/
│   ├── diagnostics/              # Per-sensor & combined hardware test sketches
│   └── echoroom/                 # Modular production ESP32 firmware
└── tools/
    ├── live_monitor.py           # Local serial-to-HTTP monitor server
    └── monitor.html              # Live monitor frontend
```

## Hardware Pinout (ESP32 DevKit)

| Component | Interface / Power | ESP32 Pin |
|---|---|---|
| DHT22 (3-pin PCB) | 3.3V, DATA | `GPIO 4` |
| GY-302 BH1750 (`0x23`) | 3.3V, I2C (`50 kHz`) | `GPIO 21` (SDA), `GPIO 22` (SCL) |
| HC-SR501 PIR | 5V (`VIN`), 3.3V OUT | `GPIO 13` |
| MQ-135 Gas Sensor | 5V (`VIN`), `10kΩ/10kΩ` divider | `GPIO 32` (`ADC1_CH4`) |

> **Note**: MQ-135 analog output (`AO`) must pass through the `10kΩ / 10kΩ` voltage divider so `GPIO 32` stays below `3.3 V`. Readings represent a relative air-quality index (`current / adaptive baseline`), not calibrated ppm.

## Quick Start

### 1. Firmware (`firmware/echoroom/`)

1. Copy `firmware/echoroom/secrets.example.h` to `firmware/echoroom/secrets.h` and fill in your Wi-Fi, Firebase RTDB, Telegram, and OTA credentials (`secrets.h` is git-ignored).
2. Compile and upload using `arduino-cli` with the `min_spiffs` partition scheme (for OTA + `LittleFS`):

```bash
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs firmware/echoroom
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs firmware/echoroom
```

### 2. Web Dashboard (`dashboard/`)

```bash
cd dashboard
cp .env.example .env.local   # Set VITE_FIREBASE_RTDB_URL
npm install
npm test                     # Run analytics unit tests
npm run dev                  # Start local dev server
```

### 3. Local Serial Monitor (`tools/`)

```bash
python3 tools/live_monitor.py
# Open http://127.0.0.1:8765
```
