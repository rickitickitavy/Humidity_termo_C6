# Design

## Context

See `proposal.md` for motivation. Today `main` always starts `WiFiController` + `MqttClient` + WHTM-03 sensing; climate MQTT already uses Zigbee-shaped attribute reports (`0x0402` / `0x0405`, `ep=1`). There is no Zigbee stack. Flash uses `partitions/no_fs_4MB.csv` (dual OTA, no filesystem); web UI is embedded via `scripts/embed_web_assets.py`. ESP32-C6 shares the 2.4 GHz radio between Wi‑Fi and Zigbee, so only one radio mode runs per boot (and after a mid-run switch).

Confirmed product rules from the request:
- GPIO2 pulldown: Low = Zigbee, High = Wi‑Fi/MQTT
- GPIO1 pulldown: High ≥ 5 s = pairing while in Zigbee
- Unpaired Zigbee boot → pairing
- ZCL switch to Wi‑Fi lasts until reboot only
- Discovery = manufacturer / model / device type (Zigbee interview + MQTT HA discovery)
- Reported climate data on Zigbee matches MQTT (T + RH)
- Blue GPIO15: pairing 1 Hz, SoftAP 3 Hz, TX/RX 0.1 s afterlight; RGB GPIO8 solid red when MQTT fails in Wi‑Fi mode

## Goals / Non-Goals

**Goals:**
- Single firmware image that boots into Zigbee router climate or existing Wi‑Fi/MQTT from GPIO2
- Zigbee HA temperature-sensor endpoint with T+RH attributes and pairing controls
- Temporary ZCL → Wi‑Fi handoff that reuses the current MQTT climate path
- Shared discovery identity strings for Zigbee and MQTT HA discovery
- Onboard LED status: blue pairing/AP/activity; RGB red for MQTT failure in Wi‑Fi mode

**Non-Goals:**
- Concurrent Wi‑Fi + Zigbee on the same boot
- Sticky Wi‑Fi override across reboot
- Changing WHTM-03/DS18B20 sensing math or MQTT attribute-report payload format
- Implementing a Zigbee coordinator or gateway
- Using the RGB LED for colors other than solid red MQTT-failure (unless later requested)

## Decisions

### 1) Arduino-ESP32 Zigbee library, router / ZCZR build
- **Choice:** Use the Arduino-ESP32 `Zigbee` library with `ZIGBEE_ROUTER` and compile with `-DZIGBEE_MODE_ZCZR`, plus a Zigbee ZCZR partition table (platform docs require ZCZR mode + ZCZR partition for router). Prefer `ZigbeeTempSensor` endpoint (supports temperature and humidity) with `setManufacturerAndModel(...)`.
- **Why:** Official C6 path; matches “temperature sensor” device type while still reporting humidity like MQTT.
- **Alternatives:** Raw esp-zigbee-sdk only (more control, more code); end-device role (rejected — router required).

### 2) Mutual exclusion: mode controller in `main`
- **Choice:** Early boot reads GPIO2 (`INPUT_PULLDOWN`). Branch starts either Zigbee services or the existing Wi‑Fi/MQTT/OTA/web path. A small `RadioMode` helper owns pin sampling, 5 s GPIO1 hold detect, and “switch to Wi‑Fi now” used by the ZCL handler.
- **Why:** Keeps current Wi‑Fi stack untouched when selected; clear single owner for mid-run handoff.
- **Alternatives:** Always init both then disable one (rejected — radio conflict and larger RAM use).

### 3) Temporary ZCL → Wi‑Fi
- **Choice:** Manufacturer-specific custom cluster on the climate endpoint:
  - Cluster `0xFC00`
  - Command `0x01` = switch to Wi‑Fi (no payload)
  - On accept: stop Zigbee stack, then start the existing Wi‑Fi + MQTT path for this boot; no NVS flag.
- **Why:** Standard clusters have no “leave Zigbee for Wi‑Fi” command; custom cluster is the documented extension path (`onCustomClusterCommand` / custom cluster ≥ `0xFC00`).
- **Alternatives:** Write a Basic/OnOff attribute (hacky, non-portable); reboot into Wi‑Fi via NVS sticky bit (rejected — user asked temporary until reboot, pin-driven next boot).

### 4) Pairing (router joins; coordinator opens permit-join)
- **Choice:** This device is a **router joining** a coordinator — not a coordinator. Unpaired / never-successfully-joined boot uses `Zigbee.role(ZIGBEE_ROUTER, erase_nvs=true)` so BDB factory-new **network steering** runs (device becomes visible while the coordinator has permit-join open). GPIO1 High ≥ 5 s → clear join marker + `Zigbee.factoryReset()` (Espressif re-pair pattern), then steering after reboot. Do **not** use `Zigbee.openNetwork` / `setRebootOpenNetwork` for this role (those only open *this* device’s network for *others* to join; ignored/wrong for making a joining router appear).
- **Why:** Matches stated pairing rules with the Arduino-ESP32 4.x API; pulldown keeps idle Low.

### 5) Discovery identity (climate sensor)
- **Choice:** Single compile-time identity for a **climate T+RH sensor** (MQTT parity: `0x0402` + `0x0405` on ep=1, **no** Power Configuration / battery):
  - Manufacturer / model: `HumidityTermo` / `Humidity_termo_C6_Climate`
  - Zigbee HA device type: Temperature Sensor `0x0302` (standard for temp+humidity climate sensors) with both measurement clusters; humidity cluster added with persistent attribute storage
  - MQTT: HA discovery for temperature + humidity entities with the same manufacturer/model
- **Why:** User directed climate T+RH introduction matching MQTT; `0x0302`+`0x0402`+`0x0405` is the common climate-sensor fingerprint (e.g. Tuya). Battery Power Config `0x0001` is not part of MQTT climate and must not appear.
- **Alternatives:** Simple Sensor `0x000C` (tried; host still showed temp+battery); Thermostat `0x0301` (rejected — HVAC control).

### 6) Arduino 4.x + keep current partition (approved)
- **Choice:** Upgrade PlatformIO platform to pioarduino **61.04.00** (Arduino-ESP32 4.0.0 / IDF 6.1.1), keep `partitions/no_fs_4MB.csv`, add `-DZIGBEE_MODE_ZCZR`. Zigbee network state uses shared `nvs` (namespace `zigbee`); no `zb_storage` partition.
- **Why:** Matches the selected “new model”; preserves dual ~1.9 MB OTA slots and embedded web assets.
- **Constraint:** First Zigbee use after 3.x → 4.x needs flash erase or `Zigbee.factoryReset()` (Espressif migration docs). Use Arduino 4.0 API: `Zigbee.role(...)` then `Zigbee.begin()`.
- **Alternatives:** Stay on 3.3.x + ZCZR partition (rejected); stay on 3.3.x without partition (old `zb_storage` model, rejected).

### 7) Sensing stays shared
- **Choice:** Always start `whtm03Sensor` in both modes. Zigbee attribute updates and MQTT publishes both read the same averaged T/RH.
- **Why:** Spec requires identical reported data to MQTT.

### 8) Status LEDs (SuperMini)
- **Choice:** Blue status on **GPIO15** (active High); WS2812 RGB on **GPIO8**. A small `StatusLed` helper owns patterns:
  - Priority: SoftAP 3 Hz > Zigbee pairing 1 Hz > idle (off) + TX/RX 0.1 s afterlight on Zigbee or MQTT traffic
  - Wi‑Fi mode only: RGB solid red while MQTT not connected; off when connected or in Zigbee mode
- **Why:** Matches confirmed operator feedback rules; pins match MakerGO C6 SuperMini / common SuperMini docs (`LED_BUILTIN` = 15, `PIN_RGB_LED` = 8).
- **Alternatives:** Only blue LED (rejected — MQTT failure needs RGB red); board-variant `#ifdef` for non-SuperMini later if needed.

## Risks / Trade-offs

- [Flash/app size] ZCZR partition shrinks app slots vs current table → Mitigation: measure binary size early; trim logs/features if needed; keep embedded assets only.
- [Partition migration] Changing partition table requires full erase / reflash; Zigbee NVS may not migrate from older layouts → Mitigation: document erase-on-upgrade; pairing after first Zigbee flash expected.
- [Mid-run Zigbee→Wi‑Fi] Stopping Zigbee and bringing up Wi‑Fi mid-boot is uncommon; stack teardown bugs possible → Mitigation: sequential stop → delay → Wi‑Fi init; reboot is recovery; temporary-only so next boot is clean.
- [Custom ZCL cluster] Hosts need a converter/handler for `0xFC00`/`0x01` → Mitigation: document cluster/command in release notes; optional later zigbee2mqtt external converter.
- [GPIO1/GPIO2 vs USB/strapping] On some C6 boards GPIO1/2 may interact with other functions → Mitigation: verify on target hardware; keep strong pulldowns as specified.
- [GPIO8/15 strapping] SuperMini LED pins are also strapping-related → Mitigation: drive only after boot; do not hold conflicting levels at reset.

## Migration Plan

1. Approve and land ZCZR build flags + partition change.
2. Flash with erase if partition layout changes.
3. Wi‑Fi path: unchanged operator flow when GPIO2 High; verify SoftAP 3 Hz blue and MQTT-fail RGB red.
4. Zigbee path: GPIO2 Low, power up, pair coordinator; verify identity + T/RH, pairing 1 Hz blue, TX/RX afterlight; test GPIO1 5 s pairing; test ZCL switch-to-Wi‑Fi then reboot back to Zigbee.

## Open Questions

- Exact manufacturer/model marketing strings if not `HumidityTermo` / `Humidity_termo_C6`.
- Whether MQTT HA discovery should use separate temp + humidity sensor configs or one device with two entities (behavior identity is fixed; entity packing can be chosen at apply).
