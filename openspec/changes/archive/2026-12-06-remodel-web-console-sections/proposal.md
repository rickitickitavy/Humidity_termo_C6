# Proposal

## Why

The climate sensor console is still a single long form (legacy “Lamp WiFi settings” chrome). Operators need the same navigable, sectioned layout used on pressure-controller / SmartHomeRouter-style consoles so Wi‑Fi, MQTT, hardware reporting, live climate, firmware update, and Zigbee pair/switch are easy to find and use.

## What Changes

- Remodel `data/index.html` + `data/css/all.css` into an **app-shell** with left **sidebar** and main panels (pressure-controller / web-console chrome: accent tokens, `.field` cards, 44px controls, English labels).
- **Sidebar sections:** Live climate, Settings, Zigbee, Update.
- **Settings** folder tabs: WiFi, MQTT, Hardware (min report interval + min change to report).
- **MQTT:** optional username and password; empty means connect without credentials.
- **Zigbee** section: Pair with zigbee router + Switch to zigbee (existing confirm + `/radioApi` behavior unchanged).
- **Update** section: firmware upload card (existing `/update/code` path).
- **Live climate:** temperature/humidity poll every 2 seconds (independent of MQTT report interval) + firmware version display.
- Fix Hardware “min change” label by escaping literal `%` as `%%` (e.g. `%%RH`) so `%param%` template substitution does not break.
- Keep existing settings save/reload and radio APIs; no change to radio/Zigbee firmware semantics beyond UI placement.
- **Out of scope:** other repositories (pressure-controller, zigbee2mqtt/SmartHomeRouter) — reference only; no edits there.

## Capabilities

### New Capabilities

- (none)

### Modified Capabilities

- `climate-console-live`: Replace flat-form console requirements with sidebar/sectioned console layout, settings tabs, dedicated Zigbee and Update panels, and live/firmware display placement.

## Impact

- `data/index.html`, `data/css/all.css` (and embedded web assets rebuild).
- Possibly light `WebServerController` / template helpers if new placeholders are needed (firmware version already exists).
- Specs under `openspec/specs/climate-console-live`.
- Firmware build bumps: propose `3.0.3`; apply deltas through `3.0.6` (MQTT credentials + live 2s + `%%` template escape).
