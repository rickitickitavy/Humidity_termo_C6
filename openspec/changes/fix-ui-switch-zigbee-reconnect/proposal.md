# Proposal

## Why

On ESP32-C6, switching from Wi-Fi to Zigbee via the web console stops Wi-Fi/MQTT and starts Zigbee, but the device fails to rejoin the Zigbee network it was paired to earlier. The RF path is shared, and the Wi-Fi compatibility layer currently stops the Wi-Fi driver without fully deinitializing it, leaving the Wi-Fi PHY/coexistence resources initialized while Zigbee tries to bring up the IEEE 802.15.4 radio. Boot-time Zigbee works because Wi-Fi was never initialized in that boot.

## What Changes

- Fully release the Wi-Fi driver/PHY when Wi-Fi is turned off, and support clean re-initialization if Wi-Fi is started again later in the same boot.
- Ensure UI-initiated **Switch to zigbee** preserves the existing Zigbee pairing/NVRAM state and reconnects to the previously paired network without opening pairing.
- Keep the current **Switch to Wi-Fi** / ZCL switch-to-Wi-Fi behavior, SoftAP recovery behavior, and next-reboot GPIO2 selection unchanged.
- Add diagnostics around the switch to confirm Wi-Fi teardown and Zigbee startup/rejoin outcome.

## Capabilities

### New Capabilities

- (none)

### Modified Capabilities

- `radio-mode-selection`: Temporary UI switch to Zigbee must release Wi-Fi RF resources before starting Zigbee and connect to the previously paired network when one exists.
- `zigbee-climate-router`: Add a requirement that a previously paired device rejoin its saved network when Zigbee starts after Wi-Fi in the same boot, without erasing NVRAM or entering pairing.

## Impact

- `src/idf_compat/WiFiCompat.cpp`: complete Wi-Fi deinit on `WIFI_OFF` and re-initialization support.
- `src/main.cpp` and/or `components/arduino_zigbee/src/ZigbeeCore.cpp`, `src/ZigbeeClimateController.cpp`: switch sequencing, diagnostics, and rejoin verification.
- No changes to MQTT, sensor, console UI, SoftAP credentials, or Zigbee endpoint definitions.
- Firmware build bumped for this proposal: `3.0.14` → `3.0.15`.
