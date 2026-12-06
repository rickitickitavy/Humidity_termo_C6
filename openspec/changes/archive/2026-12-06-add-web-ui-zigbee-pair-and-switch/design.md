# Design

## Context

Boot transport is exclusive via GPIO2 (`RadioMode::readBootMode`). Zigbee path can hand off to Wi‑Fi for this boot via existing ZCL `0xFC00`/`0x01` (unchanged). Console is `data/index.html` + `WebServerController` (`/settingsApi`, `/statusApi`). Zigbee pairing already exists via GPIO1 hold → `ZigbeeClimateController` factory-reset/pairing. See proposal.md for motivation.

## Goals / Non-Goals

**Goals:**
- HTTP + UI path for temporary Wi‑Fi→Zigbee (no pairing) until reboot
- HTTP + UI path for pair-with-router: Wi‑Fi up + Zigbee + pairing; stay Zigbee after join until reboot
- Confirm dialogs; Save/Reload labels; buttons before Save/Reload

**Non-Goals:**
- Any other repository
- Changing ZCL `0xFC00`/`0x01` behavior or adding a new ZCL command
- Sticky NVS override of GPIO2 boot selection
- Permanent concurrent Wi‑Fi+Zigbee outside the UI pair window

## Decisions

### 1) Pending flags in `main` loop (same pattern as `pendingSwitchToWifi`)
- **Choice:** UI endpoints set `pendingUiSwitchToZigbee` / `pendingUiPairZigbee`; `loop()` performs stop/start and pairing.
- **Why:** Matches existing ZCL handoff; avoids doing stack teardown inside AsyncWebServer handlers.
- **Alt:** Sync handoff in HTTP handler — rejected (re-entrancy / long work on TCP task).

### 2) Pair flow: keep existing Wi‑Fi path up, then start Zigbee + pairing
- **Choice:** If Wi‑Fi/MQTT is not running, call the same start path used at boot; then `zigbeeClimateController.begin(...)` if needed and invoke the same pairing entry used by GPIO1 (factoryReset/open join). After join, `activeTransport = Zigbee`; do not sticky-persist mode. SoftAP/STA may remain until reboot unless a later stop is required for radio stability — prefer keeping Wi‑Fi only as long as needed for the console session during pair; after join prefer Zigbee as the active climate transport (stop MQTT publish path / treat as Zigbee-owned) without requiring a reboot.
- **Why:** Matches “turn Wi‑Fi on regardless of mode, start Zigbee, pair, then stay Zigbee.”
- **Alt:** Reboot into Zigbee — rejected (user wants until-next-reboot manual override).

### 3) Switch-to-Zigbee without pairing
- **Choice:** Stop Wi‑Fi/MQTT path, start Zigbee `begin` without calling pairing/factoryReset; mark active Zigbee until reboot.
- **Why:** Explicit second button goal.

### 4) Console API
- **Choice:** Two POST endpoints (or one POST with action enum) under existing web server, e.g. `/radioApi?action=pair` / `action=switchZigbee`, returning JSON ok/error; UI `confirm()` then fetch.
- **Why:** Minimal surface; mirrors `/settingsApi` style.
- **Alt:** Fold into `/settingsApi` — weaker semantics (not a setting persist).

### 5) UI placement / labels
- **Choice:** Insert the two buttons in `.form-bottom` before Save/Reload; rename Сохранить→Save, Отмена→Reload (`location` reload of `/` or `/index.html`).
- **Why:** Matches operator request and existing climate-console-live wording.

## Risks / Trade-offs

- [ESP32-C6 Wi‑Fi + Zigbee coexistence during pair] → Keep concurrent window only for UI pair; after join prefer Zigbee as active transport; verify on hardware; if SoftAP dies after Zigbee start, document that operator finishes confirm before radio handoff completes.
- [Losing web session after switch-to-Zigbee] → Expected: Wi‑Fi stops; button only useful while still in Wi‑Fi mode.
- [Pair while already joined] → Reuse existing GPIO pairing path (factoryReset) so identity matches current product behavior.

## Migration Plan

- Flash firmware + LittleFS (`data/`) together so buttons hit new endpoints.
- Rollback: previous firmware build; no NVS migration.

## Open Questions

- None that block specs/tasks; hardware coexistence limits are verification items during apply.
