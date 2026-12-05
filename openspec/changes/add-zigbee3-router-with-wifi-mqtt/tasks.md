# Tasks

## 1. Build for Zigbee ZCZR (NVS model, keep partition)

- [x] 1.1 Pin PlatformIO to Arduino-ESP32 4.x (`61.04.00`), keep `partitions/no_fs_4MB.csv`, add `-DZIGBEE_MODE_ZCZR`, and verify `pio run` links the Zigbee ZCZR stack without requiring `zb_storage`
- [x] 1.2 Confirm firmware size fits the current dual-OTA app slots with embedded web assets still present; record size from the build output

## 2. Pins and radio mode selection

- [x] 2.1 Add GPIO1 (pairing) and GPIO2 (mode) to `include/pins.h` as `INPUT_PULLDOWN` pins and verify constants compile into the firmware
- [x] 2.2 Implement boot-time mode selection from GPIO2 (High = Zigbee, Low = Wi‑Fi/MQTT, mutually exclusive) and verify serial log shows the selected mode for both pin states
- [x] 2.3 Implement GPIO1 High held ≥ 5 s → Zigbee pairing request while in Zigbee mode, and verify short High pulses do not open pairing
- [x] 2.4 Implement temporary ZCL-driven handoff to the existing Wi‑Fi/MQTT path for the current boot only (no NVS sticky flag) and verify a reboot with GPIO2 High returns to Zigbee

## 3. Zigbee climate router

- [x] 3.1 Start Arduino-ESP32 Zigbee in router role with a `ZigbeeTempSensor` (or equivalent) temperature-sensor endpoint on `ep=1`, clusters `0x0402` and `0x0405`, and verify the device joins a Zigbee 3.0 network as a router
- [x] 3.2 On unpaired Zigbee boot, enter pairing automatically; verify a fresh/erased device opens pairing without GPIO1
- [x] 3.3 Feed averaged WHTM-03/DS18B20 T/RH into Zigbee MeasuredValue attributes using the same hundredths encoding as MQTT and verify host-visible values match a Wi‑Fi MQTT publish of the same reading
- [x] 3.4 Add manufacturer-specific cluster `0xFC00` command `0x01` (switch to Wi‑Fi), wire it to the handoff in 2.4, and verify the command stops Zigbee and starts Wi‑Fi/MQTT for that boot

## 4. Discovery identity (Zigbee + MQTT HA)

- [x] 4.1 Centralize manufacturer / model / temperature-sensor device-type identity (defaults `HumidityTermo` / `Humidity_termo_C6` unless overridden) and set them on the Zigbee endpoint; verify interview shows those fields and temperature-sensor device type
- [x] 4.2 Publish Home Assistant MQTT discovery payloads on MQTT connect in Wi‑Fi mode (and after ZCL Wi‑Fi switch) using the same manufacturer/model/device-type identity; verify HA discovery entities appear with matching identity
- [x] 4.3 Confirm existing MQTT climate attribute-report path (`cl`/`attr`/`val`/`ep`, gates, server-born republish) still works unchanged when GPIO2 is Low

## 5. Status LEDs

- [x] 5.1 Add blue GPIO15 and RGB GPIO8 pin constants and a `StatusLed` helper with SoftAP 3 Hz > pairing 1 Hz > TX/RX 0.1 s afterlight priority; verify patterns with a scope or timed observation
- [x] 5.2 Hook Zigbee and MQTT send/receive to the 0.1 s blue afterlight and verify a flash on climate publish / Zigbee report when not in pairing/AP
- [x] 5.3 Drive SoftAP → blue 3 Hz and Zigbee pairing → blue 1 Hz; verify each stops when the mode ends
- [x] 5.4 In Wi‑Fi mode drive RGB solid red while MQTT is disconnected and off when connected (and off in Zigbee mode); verify on hardware

## 6. Integration

- [ ] 6.1 End-to-end: GPIO2 Low → Wi‑Fi MQTT climate + HA discovery + SoftAP/MQTT LED behaviors; GPIO2 High → Zigbee join, identity, T/RH, pairing 1 Hz, activity flash; GPIO1 5 s pairing; ZCL `0xFC00`/`0x01` → Wi‑Fi for this boot; reboot with GPIO2 High → Zigbee again — verify each step on hardware or documented simulator evidence

## Workflow follow-up

- Archive the change after review and implementation are complete.
- Zigbee NVS migration after 3.x→4.x is handled in firmware: `Zigbee.role` retries with `erase_nvs=true` on first failure (no mandatory full-chip erase for first flash).
