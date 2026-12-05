# Proposal

## Why

The climate device already publishes temperature and humidity over Wi‑Fi/MQTT in zigbee2mqtt-compatible attribute form, but it cannot join a native Zigbee 3.0 network. Operators need a single firmware that selects Zigbee or Wi‑Fi/MQTT at boot from hardware pins, keeps the current MQTT path intact, and can temporarily leave Zigbee for Wi‑Fi when commanded over ZCL.

## What Changes

- Add Zigbee 3.0 support in **router** role as an HA **temperature sensor** endpoint.
- Report the **same climate quantities and encoding as MQTT** (temperature cluster `0x0402` and humidity cluster `0x0405`, MeasuredValue hundredths) when running in Zigbee mode.
- Select radio mode from **GPIO2** with internal pulldown: Low → Zigbee, High → Wi‑Fi/MQTT (existing behavior preserved).
- Use **GPIO1** with internal pulldown for pairing: High held for 5 seconds opens pairing; if the device is not paired at Zigbee boot, start in pairing mode.
- Publish discovery identity (manufacturer, model, device type) for **Zigbee interview** and **MQTT Home Assistant discovery**.
- Add a manufacturer-specific **ZCL command** that turns Zigbee off and starts Wi‑Fi/MQTT for the rest of this boot only; next reboot follows GPIO2 again.
- Do **not** remove or replace the current Wi‑Fi + MQTT work mode when GPIO2 selects Wi‑Fi (or after the temporary ZCL switch).
- Drive onboard LEDs for operator feedback: blue status LED for pairing / SoftAP / TX-RX activity; RGB red while MQTT is failed in Wi‑Fi mode.

## Capabilities

### New Capabilities

- `radio-mode-selection`: Boot-time Wi‑Fi vs Zigbee selection from GPIO2, GPIO1 pairing hold, and temporary ZCL-driven switch to Wi‑Fi until reboot.
- `zigbee-climate-router`: Zigbee 3.0 router climate endpoint (temperature-sensor device type) with pairing and T/RH attribute reporting aligned to the MQTT climate payloads.
- `device-discovery-identity`: Manufacturer, model, and device-type identity exposed during Zigbee discovery/interview and MQTT Home Assistant discovery.
- `status-led`: Blue GPIO15 patterns for pairing, SoftAP, and TX/RX activity; RGB GPIO8 solid red when MQTT is not connected in Wi‑Fi mode.

### Modified Capabilities

- `climate-mqtt-reporting`: Clarify that existing MQTT climate publish behavior remains the Wi‑Fi-mode path and is also used after a temporary ZCL Wi‑Fi switch; no change to attribute-report payload format.

## Impact

- Boot/`main` orchestration: mode pin read before starting either Zigbee or Wi‑Fi/MQTT stacks.
- New Zigbee controller path (Arduino-ESP32 Zigbee library, ZCZR/router build flags and partition scheme).
- Pin map: GPIO1 (pairing), GPIO2 (mode); both `INPUT_PULLDOWN`. Blue status LED on GPIO15; RGB LED on GPIO8. Existing sensor pins GPIO4/5/6 unchanged.
- MQTT path: keep current PubSubClient climate publishes; add Home Assistant discovery identity publishes; signal MQTT failure via RGB red in Wi‑Fi mode.
- Build/tooling: Zigbee router mode requires ZCZR build flags and a Zigbee-capable partition table (implementation must update `platformio.ini` / partitions with explicit approval per project config rules).
- No `FIRMWARE_VERSION_*` macros exist in this repo; no version bump during propose.
