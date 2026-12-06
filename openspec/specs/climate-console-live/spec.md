# climate-console-live Specification

## Purpose

Let the operator see live WHTM-03 temperature and humidity on the web console and configure climate reporting settings in a sectioned SoftAP console (Live climate, Settings, Zigbee, Update).

## Requirements

### Requirement: Live temperature and humidity on console
The web console SHALL show current temperature and humidity in the **Live climate** sidebar section and SHALL refresh those values every **2 seconds** while that section is active. Live refresh SHALL be independent of MQTT min report interval / min change settings.

#### Scenario: Live section open with sensor available
- **WHEN** the Live climate section is active and the sensor has produced a reading
- **THEN** the live fields update every 2 seconds with the latest temperature and humidity

#### Scenario: Live refresh ignores MQTT interval
- **WHEN** Hardware min report interval is 60 seconds (or any other MQTT publish interval)
- **THEN** Live climate still polls `/statusApi` every 2 seconds while that section is active

#### Scenario: Sensor unavailable
- **WHEN** the sensor is unavailable or has no valid reading yet
- **THEN** the live fields show a clear non-numeric placeholder (for example `—`) rather than stale fabricated numbers

### Requirement: Reporting settings UI replaces Bright
The Bright control SHALL be removed from the console. In its place the console SHALL offer editable fields for min report interval (seconds) and min change to report under Settings → Hardware, wired through the existing settings save path.

#### Scenario: Save reporting settings
- **WHEN** the operator edits min report interval and min change and clicks Save
- **THEN** those values are persisted via the settings API like other device parameters

### Requirement: Live values API
The firmware SHALL expose an HTTP GET endpoint that returns current temperature and humidity (and sensor availability) as JSON for the console poller.

#### Scenario: Status poll
- **WHEN** the console requests the live-values endpoint
- **THEN** the response includes temperature, humidity, and whether the sensor is available

### Requirement: Save and Reload button labels
The settings form actions SHALL be labeled **Save** and **Reload**. Reload SHALL reload the settings page without requiring a separate Cancel label.

#### Scenario: Labels visible
- **WHEN** the operator opens a Settings tab that can persist values
- **THEN** Save and Reload are available with those English labels

### Requirement: Zigbee pair and switch buttons after Save row
The **Zigbee** sidebar section SHALL show **Pair with zigbee router** and **Switch to zigbee**. Each SHALL ask for confirmation before invoking the corresponding radio action. Canceling confirmation SHALL leave the current transport unchanged.

#### Scenario: Pair confirm then request
- **WHEN** the operator clicks Pair with zigbee router and confirms
- **THEN** the console requests the device UI-pair action

#### Scenario: Pair cancel leaves mode
- **WHEN** the operator clicks Pair with zigbee router and dismisses confirmation
- **THEN** no radio mode change is requested

#### Scenario: Switch confirm then request
- **WHEN** the operator clicks Switch to zigbee and confirms
- **THEN** the console requests the device UI switch-to-Zigbee action

#### Scenario: Switch cancel leaves mode
- **WHEN** the operator clicks Switch to zigbee and dismisses confirmation
- **THEN** no radio mode change is requested

#### Scenario: Zigbee section hosts controls
- **WHEN** the Zigbee section is shown
- **THEN** Pair with zigbee router and Switch to zigbee are present in that section (not buried in the flat Wi‑Fi form)

### Requirement: Sidebar console shell
The console SHALL use an app-shell with a left sidebar of main sections and a main panel that shows exactly one active section at a time. Sidebar entries SHALL include at least: Live climate, Settings, Zigbee, and Update. Visual chrome SHALL follow the shared web-console language (accent tokens, field cards, min 44px interactive targets, English UI copy).

#### Scenario: Switch section
- **WHEN** the operator selects a sidebar section
- **THEN** only that section’s panel is active and visible in the main area

#### Scenario: Narrow viewport
- **WHEN** the viewport is narrow
- **THEN** the sidebar remains usable as a compact strip (horizontal or wrapped) without losing access to every section

### Requirement: Settings groups as tabs
Inside **Settings**, the console SHALL provide folder-style tabs for **WiFi**, **MQTT**, and **Hardware**. WiFi SHALL hold network SSID/password (and STA MAC if shown). MQTT SHALL hold MQTT connection and topic fields including optional username and password. Hardware SHALL hold min report interval and min change to report. Literal `%` characters in HTML templates SHALL be escaped as `%%` (for example `%%RH` renders as `%RH`) so `%param%` substitution does not corrupt the page.

#### Scenario: Open WiFi tab
- **WHEN** the operator opens Settings → WiFi
- **THEN** Wi‑Fi network fields are shown and MQTT/hardware groups are not mixed into the same panel

#### Scenario: Open MQTT tab with optional credentials
- **WHEN** the operator opens Settings → MQTT
- **THEN** MQTT username and password fields are editable, may be left empty, and empty credentials mean the device connects without MQTT auth

#### Scenario: Open Hardware tab
- **WHEN** the operator opens Settings → Hardware
- **THEN** min report interval and min change to report are editable there with intact labels and inputs (no “bad parameter name” corruption)

### Requirement: Firmware version on Live climate
The Live climate section SHALL show the current firmware version string from the device (same identity as boot/status API).

#### Scenario: Version visible
- **WHEN** the Live climate section is open
- **THEN** the firmware version is displayed as a clear readonly value

### Requirement: MQTT connection state on Live climate
The Live climate section SHALL show the current MQTT connection state as Connected or Disconnected, refreshed with the same live poll as climate values.

#### Scenario: MQTT connected
- **WHEN** the Live climate section is open and the device MQTT client is connected to the broker
- **THEN** the MQTT state field shows Connected

#### Scenario: MQTT disconnected
- **WHEN** the Live climate section is open and the device MQTT client is not connected (including Zigbee-only / no MQTT client)
- **THEN** the MQTT state field shows Disconnected

### Requirement: Update section for firmware upload
The **Update** sidebar section SHALL host the firmware file picker, progress, status, and upload action using the existing firmware update endpoint.

#### Scenario: Upload control present
- **WHEN** the operator opens Update
- **THEN** they can select a firmware `.bin` and start upload without leaving that section
