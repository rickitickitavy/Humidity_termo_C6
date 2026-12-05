# zigbee-climate-router Specification

## Purpose

Operate as a Zigbee 3.0 router climate device that presents as a temperature sensor and reports temperature and humidity with the same MeasuredValue encoding used by the MQTT climate path.

## Requirements

### Requirement: Zigbee 3.0 router role
When Zigbee mode is selected, the firmware SHALL join or operate on a Zigbee 3.0 network as a **router** (not end device, not coordinator).

#### Scenario: Zigbee boot role
- **WHEN** the device starts in Zigbee mode
- **THEN** the Zigbee stack runs in router role

### Requirement: Temperature sensor device type with humidity
The Zigbee endpoint SHALL advertise HA **temperature sensor** device type and SHALL expose temperature measurement cluster `0x0402` and relative humidity measurement cluster `0x0405`, attribute `0x0000` MeasuredValue, on endpoint `1`.

#### Scenario: Temperature attribute encoding
- **WHEN** temperature 21.50 °C is reported on Zigbee
- **THEN** MeasuredValue is signed hundredths of °C (2150)

#### Scenario: Humidity attribute encoding
- **WHEN** humidity 45.50 %RH is reported on Zigbee
- **THEN** MeasuredValue is unsigned hundredths of %RH (4550)

### Requirement: Climate values match MQTT quantities
While in Zigbee mode, reported temperature and humidity SHALL use the same sensor engineering values that the Wi‑Fi MQTT path would publish for that reading (same sources and averaging from the sensing capability).

#### Scenario: Shared reading
- **WHEN** a valid WHTM-03/DS18B20 reading exists and Zigbee mode is active
- **THEN** Zigbee temperature and humidity attributes reflect that same reading

### Requirement: Unpaired device starts pairing
If the device has no Zigbee network binding/pairing at Zigbee boot, the firmware SHALL start in pairing (open-network / join-permit) mode until paired or until pairing is otherwise closed by stack policy.

#### Scenario: First boot unpaired
- **WHEN** Zigbee mode starts and the device is not paired to a network
- **THEN** pairing mode is active without requiring GPIO1

### Requirement: No climate collect or Zigbee send during join
While Zigbee pairing/join is active (device not yet connected to a network), the firmware SHALL NOT collect WHTM-03 climate samples for the Zigbee path and SHALL NOT set or report Zigbee temperature/humidity attributes until join completes.

#### Scenario: Join in progress
- **WHEN** Zigbee mode is active and the device is not yet connected to a coordinator network
- **THEN** sensor sampling for Zigbee climate and Zigbee attribute set/report are stopped

#### Scenario: Join complete
- **WHEN** the device becomes connected to the Zigbee network after pairing
- **THEN** climate sampling and Zigbee temperature/humidity reporting may resume
