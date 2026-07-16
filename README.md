# VoltVigil AI - ESP32 Firmware

Embedded firmware for the **VoltVigil AI** smart energy meter — reads live power data at the edge and syncs it to Firebase in real time.

## Hardware
- ESP32 microcontroller
- PZEM-004T v3.0 (voltage, current, power, energy, frequency, power factor)
- DHT11 (temperature & humidity)
- SSD1306 OLED display (128x64)
- Relay module (overload cut-off)
- Status LEDs (red = sensor fault, blue = upload status)

## Features
- Reads live voltage/current/power/energy from the PZEM-004T sensor
- Reads ambient temperature/humidity from DHT11
- Validates readings against sane physical ranges before upload (garbage-data filter)
- Automatically cuts power via relay when power exceeds a configurable overload threshold
- Displays live stats across multiple OLED pages (power, energy, environment, system status)
- Uploads live readings to Firebase Realtime Database (`/latest`) and appends a history log (`/history`)
- Visual status indicators for WiFi, sensor health, and cloud upload state

## Setup

1. Install required libraries via Arduino Library Manager:
   - `PZEM004Tv30`
   - `Firebase ESP Client` (Mobizt)
   - `DHT sensor library`
   - `Adafruit GFX Library`
   - `Adafruit SSD1306`

2. Copy `config.h.example` to `config.h` and fill in your own values:
   ```
   cp config.h.example config.h
   ```
   Set your WiFi credentials, Firebase Web API key, database URL, and device path.

   > ⚠️ `config.h` is git-ignored — never commit real credentials to this repo.

3. Wire up the components to the pins defined at the top of `EnergyMonitorESP32.ino`.

4. Flash to the ESP32 via the Arduino IDE.

## Related Repositories
- Backend (Python, Heroku): _link here_
- Mobile App (Flutter): _link here_

## Project
Part of a final-year group research project — *Design and Development of an AI Enabled Edge IoT Smart Meter for Real-Time Energy Monitoring and Intelligent Recommendations* — South Eastern University of Sri Lanka.
