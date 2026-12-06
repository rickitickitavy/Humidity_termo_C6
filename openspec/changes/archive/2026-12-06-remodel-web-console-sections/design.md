# Design

## Context

Today’s console is a single vertical form in `data/index.html` with legacy large `mm`-based CSS. Pressure-controller and SmartHomeRouter (zigbee2mqtt host UI) use `app-shell` + `sidebar-nav` + `section-panel`, folder tabs, and `.field` cards with purple accent tokens. This change applies that chrome **inside Humidity_termo_C6 only**. Radio APIs (`/settingsApi`, `/statusApi`, `/radioApi`, `/update/code`) stay.

## Goals / Non-Goals

**Goals:**
- Sectioned navigation: Live climate, Settings (WiFi / MQTT / Hardware tabs), Zigbee, Update
- Friendlier controls: English labels, field cards, 44px targets, save feedback banners where easy
- Preserve save/reload, live poll, OTA, Zigbee confirm actions

**Non-Goals:**
- Editing pressure-controller or SmartHomeRouter repos
- Changing Zigbee/Wi‑Fi radio handoff semantics
- Adding a second page (`user.html`) — this product has one console page
- Replacing jQuery with fetch unless needed for a specific control (may keep jQuery or match pressure’s fetch style as convenient)

## Decisions

### 1) Sidebar + Settings tabs (not six flat sidebar items)
- **Choice:** Sidebar: Live climate, Settings, Zigbee, Update. Settings tabs: WiFi, MQTT, Hardware.
- **Why:** Matches pressure-controller UX; keeps WiFi/MQTT/hardware grouped as “settings” while giving Zigbee and Update dedicated homes as requested.
- **Alt:** Six top-level sidebar buttons — rejected for denser nav and weaker match to pressure Settings pattern.

### 2) Copy chrome tokens from web-console / pressure CSS
- **Choice:** Replace legacy `all.css` form chrome with app-shell tokens (`--accent` `#290682`, `.field`, `.btn`, `.tabs`, upload-card). Keep product-specific fields only.
- **Why:** User asked for pressure-like + SmartHomeRouter-friendly UI; shared skill already defines this language.

### 3) Live poll when Live section active
- **Choice:** Poll `/statusApi` every **2 seconds** while Live climate is active; stop (or do not start) the timer when another section is shown. Interval is fixed in the console JS — not tied to Hardware min report interval.
- **Why:** Operators need a steady live view; MQTT publish throttling must not starve the SoftAP console.

### 4) Save scope
- **Choice:** One Save writes WiFi + MQTT + hardware reporting fields (existing multi-write path); available from Settings. Reload reloads `/`.
- **Why:** Matches current API behavior; no new persistence endpoints.

### 5) Firmware version
- **Choice:** Show on Live climate (and keep `%firmwareVersion%` / status JSON). Propose bump already applied to `3.0.3`.

### 6) Optional MQTT username / password
- **Choice:** Persist `mqttUsername` / `mqttPassword` (settings version 3). Connect with `PubSubClient::connect(id, user, pass)` only when username is non-empty; otherwise anonymous `connect(id)`. Empty values are allowed on save.
- **Why:** Brokers that require auth need credentials; open brokers must keep working without them.

### 7) Template-safe Hardware labels
- **Choice:** Literal `%` in HTML templates MUST be written as `%%` (e.g. `%%RH` → rendered `%RH`) so AsyncWebServer `%param%` substitution does not swallow the following attributes.
- **Why:** A bare `%RH` was observed corrupting the min-change field into “bad parameter name…” on device.

## Risks / Trade-offs

- [Large CSS rewrite] → Port proven pressure chrome rather than inventing a third style.
- [Embedded assets size] → Rebuild via `embed_web_assets.py`; watch flash budget (already dual-OTA).
- [jQuery vs fetch] → Prefer minimal churn; either keep jQuery or migrate save/live helpers to fetch like pressure.

## Migration Plan

- Flash firmware with new embedded HTML/CSS together.
- No EEPROM migration.

## Open Questions

- None blocking; six top-level sidebar vs Settings tabs recorded above as Decision 1.
