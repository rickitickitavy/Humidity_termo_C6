# Design

## Context

See proposal.md for motivation. Current stack: ESP32-C6 Arduino / PlatformIO, EEPROM `GlobalSettings` (version 2 after this change), MQTT via `PubSubClient` on STA only, web UI embedded from `data/` with template `%param%` substitution plus live poll. Zigbee packet style is taken from zigbee2mqtt (`cl=0xHHHH,attr=0xHHHH,val=0xHHHH` plus `ep=`), clusters `0x0402` / `0x0405`, attr `0x0000`, values in hundredths.

**Correction:** sensing hardware is **WHTM-03** (analog 0–3 V dual out), not SHT21/I2C.

## Goals / Non-Goals

**Goals:**
- Clean WHTM-03 ADC read path + reporting gate + Zigbee-format MQTT publish + 1 s console live view
- Remove Bright end-to-end (settings, UI, defaults, logs)
- Keep EEPROM migration simple (bump `GLOBAL_CURRENT_SETTINGS_VERSION`)

**Non-Goals:**
- Zigbee radio / ZCL stack on this C6 (MQTT text compatibility only)
- Multi-endpoint climate (`ep` fixed to 1)
- Filesystem / LittleFS (already removed)
- Changing Wi-Fi SoftAP recovery behavior

## Decisions

1. **Sensors: WHTM-03 analog + optional DS18B20**  
   - Humidity always from WHTM-03 GPIO5.  
   - Temperature: DS18B20 on GPIO4 if present; else WHTM-03 analog GPIO6.  
   - Analog via `analogReadMilliVolts` (12-bit, `ADC_11db`). Maps: `RH% = V/0.03`; `T°C = -20 + (V/3)×100`.  
   - Climate values: sample every 0.2 s for 2 s, then average.

2. **Pins**  
   - `kWhtm03HumidityAdcPin = 5`, `kWhtm03TemperatureAdcPin = 6`, `kDs18b20Pin = 4` in `include/pins.h`.  
   - DS18B20: 3.3 V + GND + data with 4.7 kΩ pull-up to 3.3 V.

3. **Settings model**  
   - Replace `float bright` with `long minReportIntervalSec` and `float minChangeToReport`.  
   - Bump settings version; on upgrade, defaults interval 60 s, min change 0.1.  
   - Register `device>minReportIntervalSec` and `device>minChangeToReport`; delete `device>bright`.

4. **Reporting gate**  
   - Track per-quantity last published engineering value + timestamp.  
   - Publish T and RH independently when each passes interval + |Δ| ≥ min change.  
   - Initial report after MQTT connect: allow one publish per quantity with valid reading.

5. **MQTT payload**  
   - Topics: `settingsPrefix/mqttDeviceName` for STATE, command, and deviceReady.  
   - Climate body examples: `cl=0x0402,attr=0x0000,val=0x086E,ep=1`.

6. **Console live view**  
   - `GET /statusApi` JSON with availability + T/RH.  
   - Live fields after Save/Reload; 1 s poller. Literal `%` in HTML must be `%%`.

7. **Main loop**  
   - Sample ~1 s for console; MQTT gate uses settings intervals independently.

## Risks / Trade-offs

- **[Risk] Module powered from 5 V while outs exceed ADC range** → Spec outs are 0–3 V; verify on hardware.  
- **[Risk] Shared min-change for °C and %RH may feel coarse** → Document units; can split later.  
- **[Risk] Settings struct size/layout change** → Version bump + default init on mismatch.

## Migration Plan

1. Flash new firmware.  
2. On first boot with new settings version, defaults for reporting replace Bright.  
3. Operator sets interval/min-change in UI.

## Open Questions

- ~~Sensor type / pins / MQTT topic~~ — resolved: WHTM-03; H=GPIO7, T=GPIO6; bare `topicTheDeviceState`.
