# Tasks

## 1. Pins and dependencies

- [x] 1.1 Confirm with operator: humidity ADC GPIO and temperature ADC GPIO; record in `include/pins.h` as `kWhtm03HumidityAdcPin` / `kWhtm03TemperatureAdcPin` — verify header matches H=7, T=6
- [x] 1.2 Confirm MQTT publish topic rule (`topicTheDeviceState` alone vs `topicTheDeviceState/mqttDeviceName`) and document the choice in a one-line comment at the publish site — verify by reading that comment + publish call
- [x] 1.3 Remove RobTillaart `SHT2x` from `platformio.ini` / libdeps; verify `pio run -e esp32-c6` succeeds without Wire/SHT2x for climate

## 2. Settings: remove Bright, add reporting thresholds

- [x] 2.1 Replace `GlobalSettings::bright` with `minReportIntervalSec` and `minChangeToReport`; bump `GLOBAL_CURRENT_SETTINGS_VERSION`; on upgrade/init set defaults and drop Bright — verify by compiling and checking defaults in `SettingsManager` logs after a version bump path
- [x] 2.2 Update `SettingsNavigator` descriptors: remove `device>bright`; add the two new params — verify template names resolve via `getSettingByName` for the new keys and fail/miss for `device>bright`
- [x] 2.3 Update `data/index.html` save/load UI: remove Bright; add Min report interval (sec) and min change to report — verify embed rebuild includes the new fields and omits Bright

## 3. WHTM-03 sensing

- [x] 3.1 Implement WHTM-03 ADC helper (`analogReadMilliVolts`, multi-sample) with 0–3 V → T/RH maps — verify boot log shows first-sample volts and converted values
- [x] 3.2 Wire sensing into `loop()` (~1 s sample cadence) without blocking Wi-Fi/MQTT — verify device stays responsive on web while sampling

## 4. MQTT Zigbee-format reporting

- [x] 4.1 Add publish helpers encoding T/RH as `cl=0x0402|0x0405,attr=0x0000,val=0xHHHH,ep=1` (hundredths) — verify unit test style log or manual encode of known values (21.50 °C → `0x086E`, 45.50% → `0x11C6`)
- [x] 4.2 Implement per-quantity min-interval + min-change gate and initial publish after MQTT connect — verify no publish when Δ too small / interval not met; verify publish when both met
- [x] 4.3 Call reporting from `loop`/`MqttClient::dispatch` only when STA+MQTT connected — verify SoftAP-only produces no climate publishes

## 5. Web console live view

- [x] 5.1 Add HTTP GET live JSON endpoint (availability + temperatureC + humidityPct) — verify with curl/browser against a running device or unit of response builder
- [x] 5.2 After Save/Reload buttons, add live T/H fields and 1 s JS poller; placeholder when unavailable — verify browser updates ~1 Hz and Bright is gone
- [x] 5.3 Rebuild embedded assets (`pio run`) and confirm firmware links — verify `pio run -e esp32-c6` succeeds

## 6. Integration check

- [ ] 6.1 End-to-end on hardware: boot → live UI values → MQTT messages in zigbee format when thresholds met — verify with MQTT subscriber and web console
