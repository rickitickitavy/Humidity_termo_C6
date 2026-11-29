# Proposal

## Why

The device needs to measure ambient temperature and humidity with a **WHTM-03** analog sensor and publish them in the same Zigbee-style MQTT packet format used by the zigbee2mqtt gateway, so home automation can treat this C6 node like other climate sensors. Unused “Bright” settings must be replaced with reporting thresholds that control when MQTT publishes fire.

## What Changes

- Add **WHTM-03** (analog 0–3 V) temperature/humidity support via ADC (`analogReadMilliVolts`).
- **BREAKING** (settings): remove `device>bright` / `GlobalSettings::bright` and all UI/save/log paths for it.
- Add persisted settings: **Min report interval (sec)** and **min change to report** (publish when the value moves by at least this amount since the last report, subject to the min interval).
- Publish temperature and humidity over MQTT using zigbee2mqtt attribute-report style payloads (`cl=…,attr=…,val=…,ep=…`).
- Web console: after Save/Reload, show live temperature and humidity fields that auto-refresh every 1 second.
- Keep the already-saved English UI label edits (`Settings` / `Save` / `Reload`) as the baseline for further console work in this change.

## Capabilities

### New Capabilities

- `whtm03-sensing`: Read temperature (°C) and relative humidity (%) from a WHTM-03 over two ADC GPIOs.
- `climate-mqtt-reporting`: Decide when to publish climate readings and emit Zigbee-format MQTT attribute reports.
- `climate-console-live`: Expose current temperature/humidity on the web console with 1 s refresh, and edit reporting settings instead of Bright.

### Modified Capabilities

- (none — project specs inventory is empty)

## Impact

- Firmware: `Whtm03Sensor`, `pins.h`, settings version bump / migration, MQTT publish path, main loop sampling, web `/statusApi`, `data/index.html` + embed script.
- Dependencies: no SHT2x / Wire for climate sensing.
- Hardware: humidity analog out → **GPIO5**, temperature analog out → **GPIO6** (operator confirmed; ESP32-C6 ADC is GPIO0–6 only). Module typically 5 V supply; outs are 0–3 V (ADC-safe).
- Topics: STATE / command / deviceReady are `settingsPrefix/mqttDeviceName`.
