# Tasks

## 1. Chrome and shell markup

- [x] 1.1 Replace `data/css/all.css` with app-shell / sidebar / tabs / field / button / upload-card chrome (pressure-controller language) and verify layout tokens render without legacy `mm` form breakage
- [x] 1.2 Restructure `data/index.html` into sidebar sections Live climate, Settings, Zigbee, Update with Settings tabs WiFi / MQTT / Hardware and verify only one section/tab is active at a time

## 2. Section content wiring

- [x] 2.1 Move WiFi, MQTT, and hardware reporting fields into their Settings tabs; keep Save/Reload; verify save still persists via `/settingsApi`
- [x] 2.2 Place live temperature/humidity + firmware version in Live climate and poll `/statusApi` while that section is active; verify values update ~1s
- [x] 2.3 Place Pair / Switch Zigbee controls (with confirms) in the Zigbee section wired to `/radioApi`; verify confirm/cancel behavior unchanged
- [x] 2.4 Move firmware upload UI into Update; verify `/update/code` upload still works

## 3. Build and smoke

- [x] 3.1 Rebuild embedded web assets and firmware; verify `FIRMWARE_VERSION_STR` is `3.0.3` (or later if bumped again during apply) and UI strings appear in the embedded HTML
- [ ] 3.2 On-device or SoftAP smoke: navigate all sidebar sections/tabs, save settings, view live climate, open Zigbee confirms (cancel path), open Update picker

## 4. Apply follow-ups (MQTT auth, live 2s, Hardware label)

- [x] 4.1 Add optional MQTT username/password (settings v3, UI MQTT tab, connect only when username set; empty clears/omits auth)
- [x] 4.2 Fix Hardware min-change label (literal `%` as `%%`, e.g. `%%RH`) so template substitution does not corrupt the field
- [x] 4.3 Live climate poll `/statusApi` every 2 seconds while Live is active (independent of MQTT report interval)
- [x] 4.4 Rebuild embed + firmware at `3.0.5` and verify MQTT fields + intact Hardware label strings in embedded HTML

## Workflow follow-up

- Archive the change after review and smoke are satisfied.
