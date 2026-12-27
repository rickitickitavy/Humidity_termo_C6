# Tasks

## 1. Wi-Fi Teardown and Re-Initialization

- [x] 1.1 Update `src/idf_compat/WiFiCompat.cpp` so `WiFi.mode(WIFI_OFF)` stops the driver, clears the mode, calls `esp_wifi_deinit()`, and marks the driver uninitialized and destroys the default Wi-Fi netifs before deinit while preserving reusable event-loop/event-group state; verify the firmware still builds with `pio run -e esp32-c6`.
- [x] 1.2 Make `ensureInit()` safely reinitialize the Wi-Fi driver after a previous deinit (call `esp_wifi_init`, restore RAM storage, recreate the default netifs, enable Wi-Fi/802.15.4 coexistence for that init cycle, and avoid duplicate event registration); verify repeated UI switch cycles compile and keep event registration valid.
- [ ] 1.3 Add serial diagnostic logs for Wi-Fi stop/deinit and re-init; verify the log shows complete Wi-Fi teardown before Zigbee starts on an UI switch.
- [x] 1.4 Verify Wi-Fi teardown releases the shared PHY modem flag (serial log confirms the driver clears `PHY_MODEM_WIFI` before deinit), so the fix focuses on using the normal Zigbee boot/NVRAM channel path rather than manual PIB restore; verify firmware builds with `pio run -e esp32-c6`.

## 2. UI Switch to Zigbee Rejoin

- [ ] 2.1 Implement UI **Switch to zigbee** via a one-shot non-persistent `RTC_NOINIT` boot override that clears itself during the Zigbee boot, so Zigbee runs the normal boot/NVRAM channel/rejoin path without calling `requestPairing()` or erasing `zb_storage`; verify serial logs show the one-shot Zigbee boot, saved paired state, and next reboot follows GPIO2.
- [ ] 2.2 Add Zigbee startup/rejoin diagnostics in `ZigbeeClimateController::begin()` / `ZigbeeCore` (paired flag, NVS erase decision, connected/rejoin signals, boot network channel, saved stack vs PIB radio channel); verify logs distinguish saved-network rejoin from factory-new pairing and show the real paired channel.
- [ ] 2.3 Verify on hardware or detailed serial capture that a previously paired device performs UI **Switch to zigbee** and rejoins the earlier network, resumes temperature/humidity reporting, and does not enter pairing; record the observed log.
- [ ] 2.4 Verify regression paths: UI **Switch to Wi-Fi** still connects to saved Wi-Fi or enters recovery AP, ZCL switch-to-WiFi still works, and a reboot follows GPIO2 selection.

## 3. Verification

- [x] 3.1 Run `pio run -e esp32-c6` and `openspec validate fix-ui-switch-zigbee-reconnect --strict`; verify build and change validation succeed.

## Workflow follow-up

- Archive the change after implementation and verification.
- Commit and push via the project feature-branch workflow.
