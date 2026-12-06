# climate-console-live Specification

## Purpose

Let the operator see live WHTM-03 temperature and humidity on the web console and configure climate reporting settings in place of Bright.

## Requirements

### Requirement: Live temperature and humidity on console
The web console SHALL show current temperature and humidity in a field group placed after the Save and Reload buttons, and SHALL refresh those values about every 1 second while the page is open.

#### Scenario: Page open with sensor available
- **WHEN** the settings page is open and the sensor has produced a reading
- **THEN** the live fields update approximately once per second with the latest temperature and humidity

#### Scenario: Sensor unavailable
- **WHEN** the sensor is unavailable or has no valid reading yet
- **THEN** the live fields show a clear non-numeric placeholder (for example `—`) rather than stale fabricated numbers

### Requirement: Reporting settings UI replaces Bright
The Bright control SHALL be removed from the console. In its place the console SHALL offer editable fields for min report interval (seconds) and min change to report, wired through the existing settings save path.

#### Scenario: Save reporting settings
- **WHEN** the operator edits min report interval and min change and clicks Save
- **THEN** those values are persisted via the settings API like other device parameters

### Requirement: Live values API
The firmware SHALL expose an HTTP GET endpoint that returns current temperature and humidity (and sensor availability) as JSON for the console poller.

#### Scenario: Status poll
- **WHEN** the console requests the live-values endpoint
- **THEN** the response includes temperature, humidity, and whether the sensor is available

### Requirement: Save and Reload button labels
The settings form bottom actions SHALL be labeled **Save** and **Reload**. Reload SHALL reload the settings page without requiring a separate Cancel label.

#### Scenario: Labels visible
- **WHEN** the operator opens the settings page
- **THEN** the bottom actions show Save and Reload (not Cancel / non-English Save)

### Requirement: Zigbee pair and switch buttons after Save row
The console SHALL show **Save** and **Reload** on the first bottom-action row, and **Pair with zigbee router** and **Switch to zigbee** on the next row. Each Zigbee action SHALL ask for confirmation before invoking the corresponding radio action. Canceling confirmation SHALL leave the current transport unchanged.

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

#### Scenario: Button rows
- **WHEN** the settings form bottom actions are shown
- **THEN** Save and Reload appear on the first row and Pair with zigbee router and Switch to zigbee appear on the next row
