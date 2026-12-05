# climate-mqtt-reporting Specification

## Purpose

Publish WHTM-03 temperature and humidity to MQTT using zigbee2mqtt-compatible attribute report packets, gated by minimum interval and minimum change thresholds that replace the removed Bright setting.

## Requirements

### Requirement: Reporting settings replace Bright
The device SHALL persist two climate-reporting settings and SHALL NOT persist or expose `bright`:
- minimum report interval in seconds
- minimum change to report (absolute delta in the same engineering units as the live value: °C for temperature, %RH for humidity)

#### Scenario: Settings round-trip
- **WHEN** the operator saves min report interval and min change via the web console
- **THEN** those values reload after reboot and appear again in the settings UI

#### Scenario: Bright removed
- **WHEN** settings are loaded or the web console is rendered
- **THEN** no Bright field or `device>bright` parameter is present

### Requirement: Zigbee-format MQTT climate publishes
When MQTT is connected and a climate value is eligible to report, the firmware SHALL publish separate temperature and humidity messages on the device state topic path using zigbee2mqtt attribute-report bodies of the form `cl=0xHHHH,attr=0xHHHH,val=0xHHHH,ep=N` (key name `val=`, not `vl=`).

#### Scenario: Temperature cluster and attribute
- **WHEN** temperature is reported
- **THEN** the payload uses cluster `0x0402`, attribute `0x0000`, and endpoint `ep=1`

#### Scenario: Humidity cluster and attribute
- **WHEN** humidity is reported
- **THEN** the payload uses cluster `0x0405`, attribute `0x0000`, and endpoint `ep=1`

#### Scenario: Temperature publish encoding
- **WHEN** temperature 21.50 °C is reported
- **THEN** `val` is the Zigbee MeasuredValue in signed hundredths of °C as hex, e.g. `val=0x086E` (2150)

#### Scenario: Humidity publish encoding
- **WHEN** humidity 45.50 %RH is reported
- **THEN** `val` is the Zigbee MeasuredValue in unsigned hundredths of %RH as hex, e.g. `val=0x11C6` (4550)

### Requirement: Min interval and min change gate publishes
A climate quantity SHALL be published only when both are true since that quantity’s last successful publish:
1. at least **min report interval** seconds have elapsed, and
2. the absolute difference from the last published engineering value is greater than or equal to **min change to report**

#### Scenario: Change too small
- **WHEN** the min interval has elapsed but the absolute change since last publish is below min change
- **THEN** the firmware does not publish that quantity

#### Scenario: Interval not elapsed
- **WHEN** the absolute change meets min change but the min interval has not elapsed
- **THEN** the firmware does not publish that quantity yet

#### Scenario: First publish after connect
- **WHEN** MQTT becomes connected and a valid reading exists and no prior publish exists for that quantity in this run
- **THEN** the firmware may publish once without requiring a prior baseline change (treat as initial report), still requiring a valid sensor value

### Requirement: No publish without MQTT STA link
The firmware SHALL NOT attempt climate MQTT publishes while Wi-Fi STA is disconnected or the MQTT client is not connected.

#### Scenario: SoftAP only
- **WHEN** the device is in SoftAP recovery mode without STA
- **THEN** no climate MQTT publishes are attempted

### Requirement: Republish climate on server born
When MQTT is connected and a valid climate reading exists, the firmware SHALL treat a message on `topicToListenServerWasBorn` with payload `online` as a forced republish trigger: it SHALL publish current temperature and humidity on the device state topic path without requiring min report interval or min change since the last publish.

#### Scenario: Server born online
- **WHEN** the device receives an MQTT message on the configured server-born topic with payload `online` and has a valid sensor reading
- **THEN** the firmware publishes both temperature and humidity climate messages on the next climate publish pass, ignoring min interval and min change gates

#### Scenario: Non-online born payload
- **WHEN** the device receives a message on the server-born topic whose payload is not `online`
- **THEN** the firmware does not clear the climate publish gates for that message

### Requirement: Wi-Fi mode keeps existing MQTT climate path
When the device is in Wi‑Fi mode (GPIO2 High at boot, or after a temporary ZCL switch to Wi‑Fi), the firmware SHALL keep the existing climate MQTT publish behavior: zigbee2mqtt-compatible `cl`/`attr`/`val`/`ep` attribute-report bodies, min interval and min change gates, and server-born forced republish. Zigbee mode SHALL NOT replace or remove this Wi‑Fi MQTT path.

#### Scenario: GPIO2 High unchanged
- **WHEN** GPIO2 is High at boot and MQTT is connected with a valid reading
- **THEN** temperature and humidity are published on the device state topic using the existing attribute-report payload format

#### Scenario: After temporary ZCL Wi-Fi switch
- **WHEN** the device has switched from Zigbee to Wi‑Fi for this boot and MQTT is connected with a valid reading
- **THEN** climate MQTT publishes use the same path and payload format as a normal Wi‑Fi boot
