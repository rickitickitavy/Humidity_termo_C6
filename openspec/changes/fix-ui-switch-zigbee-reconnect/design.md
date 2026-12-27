# Design

## Context

See `proposal.md` — Why. On ESP32-C6 Wi-Fi and IEEE 802.15.4 share one RF path.

Current switch flow:
- `stopWifiMqttPath()` deletes MQTT/Wi-Fi controller objects, calls `WiFi.disconnect(true, true)` and `WiFi.mode(WIFI_OFF)`.
- The ESP-IDF compatibility layer's `WiFiClass::mode(WIFI_MODE_NULL)` calls `esp_wifi_stop()` and `esp_wifi_set_mode(WIFI_MODE_NULL)`, but never `esp_wifi_deinit()`.
- `startZigbeePath()` then starts or resumes the Zigbee stack. If this is the first Zigbee start in the boot, `Zigbee.begin()` loads the saved network from `zb_storage` and expects the radio to rejoin it.

The Wi-Fi PHY/coexistence resources remain initialized after Wi-Fi is turned off. The upstream Arduino Wi-Fi compatibility layer calls `wifiLowLevelDeinit()` (which calls `esp_wifi_deinit()`) from `espWiFiStop()` for this reason, and Zigbee resume already waits briefly after Wi-Fi teardown before re-enabling 802.15.4. Without full Wi-Fi deinit, Zigbee can start but cannot associate/rejoin after Wi-Fi has been used in the same boot.

## Goals / Non-Goals

**Goals:**
- Release Wi-Fi driver/PHY resources completely when Wi-Fi is turned off.
- Keep Wi-Fi re-initializable later in the same boot (UI switch/pair flows can start Wi-Fi again after Zigbee).
- Preserve saved Zigbee credentials and rejoin the previously paired network on UI **Switch to zigbee**, without opening pairing.
- Keep existing ZCL switch-to-Wi-Fi, SoftAP recovery, and reboot/pin-selection behavior unchanged.

**Non-Goals:**
- No changes to Zigbee endpoints, clusters, reporting cadence, or pairing/reset policy.
- No changes to settings storage, partition table, or NVS layout.
- No concurrent Wi-Fi + Zigbee operation outside the existing UI-pair window.

## Decisions

- **Full Wi-Fi deinit on `WIFI_OFF`:** After stopping the driver and clearing the mode, destroy the default Wi-Fi netifs, then call `esp_wifi_deinit()` and mark the Wi-Fi driver uninitialized while keeping the event loop/event group reusable. On the next `ensureInit()`, call `esp_wifi_init()` again, restore RAM storage, recreate default Wi-Fi netifs, and re-enable Wi-Fi/802.15.4 coexistence for that init cycle.
  - Alternative: leave Wi-Fi initialized and rely solely on coexistence — rejected because the failed UI switch shows the shared radio is not handed back reliably, and it matches the known ESP32-C6 Zigbee/Wi-Fi RF issue.
- **Destroy/recreate default Wi-Fi netifs across off/on while keeping event loop/event group alive:** Default Wi-Fi netifs hold Wi-Fi driver interface handles that become stale after `esp_wifi_deinit()`. Destroying them with `esp_netif_destroy_default_wifi()` before deinit and recreating them in `ensureInit()` matches the Arduino low-level deinit/reinit sequence; keeping them alive would risk stale driver handles on the next Wi-Fi start.
- **Use the normal Zigbee boot path for UI switch:** A resumed old stack can carry stale radio/channel state and does not rerun the boot rejoin logic. On **Switch to zigbee**, arm a one-shot `RTC_NOINIT` magic pair and reboot. The next boot consumes and clears the magic, selects Zigbee, and runs the same NVRAM load/channel/rejoin path as a normal Zigbee boot (no pairing reset, no sticky NVS override). The next reboot follows GPIO2 again.
- **Save stack network values for any resume path:** `radioPibSave()` now sources channel/PAN/short address from the Zigbee stack (`esp_zb_get_current_channel()`/`esp_zb_get_pan_id()`/`esp_zb_get_short_address()`), matching the boot logic, and logs both stack channel and radio PIB channel.
- **Verify shared PHY handoff:** The serial log confirms `esp_wifi_deinit()` already clears the `PHY_MODEM_WIFI` flag (`Clear the flag of Wi-Fi before it's set`), so no extra PHY release is needed; the observed failure is caused by resuming a paused stack with stale radio/channel state rather than a fresh boot from NVRAM.
- **Rebuild/verify with diagnostics:** Add log lines around Wi-Fi deinit and Zigbee startup/rejoin so a serial capture confirms the radio handoff and whether the saved network rejoin succeeds.

## Risks / Trade-offs

- [Wi-Fi driver deinit races with pending netif/event callbacks] → Stop/disconnect first, clear the mode, deinit only from the main control path, and guard re-init with explicit state.
- [Zigbee starts too soon after Wi-Fi deinit] → Keep the existing switch delay and the 50 ms delay before re-enabling 802.15.4 on resume; verify via serial log.
- [Repeated UI switch cycles reinitialize Wi-Fi unexpectedly] → Make `ensureInit()` idempotent and reuse netifs/event group; keep SoftAP/STA setup unchanged.
- [Saved Zigbee network accidentally erased] → Do not change `gJoinedPersisted`/endpoint-revision logic and assert via logs that erase is false when switching on a paired device.

## Migration Plan

- No NVS/partition migration; existing paired Zigbee network and Wi-Fi settings remain valid.
- Deploy new firmware build; verify UI **Switch to zigbee** rejoins the previously paired network and resumes reporting, then verify **Switch to Wi-Fi** still connects to saved Wi-Fi/AP recovery.
- Rollback: restore the prior firmware build; no data migration is required.
