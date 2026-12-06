# Proposal

## Why

Operators need to move this climate sensor into Zigbee from the web console without relying on GPIO2 or a physical GPIO1 hold: either open pairing toward a Zigbee router, or switch into Zigbee for the rest of this boot when already configured. Today the console only exposes Save/Cancel-style actions and transport follows GPIO2 exclusively after boot (aside from the existing ZCL Zigbee→Wi‑Fi override).

## What Changes

- Add console button **Pair with zigbee router** with a confirm dialog; on confirm, ensure Wi‑Fi is on (regardless of current transport), start the Zigbee stack, and enter pairing. After pairing completes, remain in Zigbee until reboot; reboot follows GPIO2 again.
- Add console button **Switch to zigbee** with a confirm dialog; on confirm, switch from Wi‑Fi to Zigbee for this boot without entering pairing (manual override even when GPIO2 selected Wi‑Fi). Reboot follows GPIO2 again.
- Place both buttons immediately before **Save** and **Reload**; rename the existing bottom actions to English **Save** and **Reload** (Reload replaces the current cancel/home navigation label).
- **Out of scope:** other repositories (host, zigbee2mqtt, SmartHomeRouter). Do not change the existing ZCL `0xFC00` / `0x01` Zigbee→Wi‑Fi command.

## Capabilities

### New Capabilities

- (none)

### Modified Capabilities

- `radio-mode-selection`: Allow a temporary UI-driven Wi‑Fi→Zigbee switch until reboot; allow a short concurrent Wi‑Fi+Zigbee window only for the UI pair flow; after successful UI pairing stay in Zigbee until reboot. Boot GPIO2 selection and existing temporary ZCL Zigbee→Wi‑Fi remain.
- `climate-console-live`: Add Pair / Switch-to-Zigbee controls with confirmation before Save and Reload; require Save and Reload button labels.

## Impact

- `data/index.html` (and related console JS): new buttons, confirm dialogs, Save/Reload labels, HTTP calls.
- `WebServerController` (+ possibly thin helpers): HTTP endpoints to request pair / switch-to-Zigbee.
- `main.cpp`, `ZigbeeClimateController`, Wi‑Fi path start/stop: handoff and pairing entry without sticky NVS mode override.
- Specs under `openspec/specs/radio-mode-selection` and `openspec/specs/climate-console-live`.
- No changes outside this repository; no change to ZCL `0xFC00`/`0x01` semantics.
