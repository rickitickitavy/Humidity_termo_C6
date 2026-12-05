# device-discovery-identity Specification

## Purpose

Advertise stable device identity (manufacturer, model, and climate-sensor device type) during Zigbee discovery/interview and MQTT Home Assistant discovery so hosts can classify the device as a climate T+RH sensor (same measurements as MQTT), not temperature-only.

## Requirements

### Requirement: Zigbee discovery identity
In Zigbee mode the firmware SHALL expose manufacturer name, model identifier, and a climate multi-measurement device type through standard Zigbee basic/descriptor discovery so a coordinator or zigbee2mqtt-style host can identify the device during interview as a climate sensor that reports temperature and humidity.

#### Scenario: Interview reads identity
- **WHEN** a Zigbee host interviews the joined device
- **THEN** manufacturer, model (`Humidity_termo_C6_Climate`), and climate device type (`0x0302`) are available from discovery attributes/descriptors, with input clusters including Temperature Measurement `0x0402` and Relative Humidity Measurement `0x0405` on endpoint `1`, and **without** Power Configuration `0x0001` / battery percentage

### Requirement: MQTT Home Assistant discovery identity
In Wi‑Fi/MQTT mode (including after a temporary ZCL switch to Wi‑Fi) the firmware SHALL publish Home Assistant MQTT discovery payloads that include manufacturer, model, and climate measurement device classes consistent with the Zigbee discovery identity for this product (temperature + humidity entities).

#### Scenario: Discovery on MQTT connect
- **WHEN** MQTT becomes connected in Wi‑Fi mode
- **THEN** the firmware publishes Home Assistant discovery messages that include manufacturer, model, and temperature + humidity device classes

#### Scenario: Identity matches Zigbee
- **WHEN** discovery identity is published over MQTT
- **THEN** manufacturer and model match the values advertised on Zigbee for the same firmware build
