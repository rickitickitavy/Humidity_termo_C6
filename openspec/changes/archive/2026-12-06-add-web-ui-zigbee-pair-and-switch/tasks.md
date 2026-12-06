# Tasks

## 1. Firmware radio handoff

- [x] 1.1 Add pending flags and `loop()` handlers for UI switch-to-Zigbee (stop Wi‑Fi/MQTT, start Zigbee, no pairing) and verify serial/logs show Zigbee active without pairing after the request
- [x] 1.2 Add UI pair handler: ensure Wi‑Fi path is running, start Zigbee if needed, enter the same pairing path as GPIO1, stay Zigbee after join; verify logs show Wi‑Fi up + pairing then Zigbee remains after join
- [x] 1.3 Confirm reboot after either UI action re-reads GPIO2 (no sticky NVS mode) and verify High→Zigbee / Low→Wi‑Fi on the next boot
- [x] 1.4 Leave ZCL `0xFC00`/`0x01` Zigbee→Wi‑Fi path unchanged and verify it still compiles/links with the new handoff code

## 2. HTTP API

- [x] 2.1 Expose POST endpoints (or one actioned endpoint) for pair and switch-to-Zigbee that only set pending flags and return JSON; verify with curl/browser that handlers return ok without performing stack teardown inline
- [x] 2.2 Reject or no-op switch-to-Zigbee when already in Zigbee (document response) and verify the console gets a clear JSON result

## 3. Web console

- [x] 3.1 Rename bottom actions to **Save** and **Reload** in `data/index.html` and verify labels on the settings page
- [x] 3.2 Add **Pair with zigbee router** and **Switch to zigbee** before Save/Reload with confirm dialogs wired to the new endpoints; verify cancel does nothing and confirm hits the API
- [x] 3.3 Build firmware and confirm LittleFS/`data` assets include the updated console

## 4. Integration check

- [ ] 4.1 From Wi‑Fi mode: Switch to zigbee → device leaves Wi‑Fi climate path and runs Zigbee without pairing until reboot; reboot with GPIO2 Low returns Wi‑Fi
- [ ] 4.2 From Wi‑Fi mode: Pair with zigbee router → confirm → Wi‑Fi up, pairing active, then stay Zigbee after join; reboot follows GPIO2

## Workflow follow-up

- Archive the change after review and hardware verification are satisfied.
