# status-led Specification

## Purpose

Show operator status on the SuperMini blue LED and RGB LED: pairing, SoftAP, radio activity flashes, and MQTT failure in Wi‑Fi mode.

## Requirements

### Requirement: Blue LED activity afterlight
On each Zigbee or MQTT send or receive, the firmware SHALL turn the blue status LED (GPIO15) on for **0.1 s** (“afterlight”). While Zigbee pairing mode or SoftAP recovery mode is active, continuous mode blink patterns SHALL take priority over activity afterlight.

#### Scenario: MQTT publish flash
- **WHEN** the device successfully publishes an MQTT climate message and is not in SoftAP or Zigbee pairing mode
- **THEN** the blue LED is on for 0.1 s

#### Scenario: Zigbee traffic flash
- **WHEN** the device sends or receives a Zigbee application data frame and is not in SoftAP or Zigbee pairing mode
- **THEN** the blue LED is on for 0.1 s

### Requirement: Blue LED pairing blink
While Zigbee pairing mode is active, the firmware SHALL blink the blue status LED at **1 Hz** with approximately 50% duty cycle.

#### Scenario: Pairing active
- **WHEN** Zigbee pairing/open-network mode is active
- **THEN** the blue LED blinks at 1 Hz

#### Scenario: Pairing ends
- **WHEN** pairing mode ends
- **THEN** the 1 Hz pairing blink stops

### Requirement: Blue LED SoftAP blink
While SoftAP recovery (AP) mode is active, the firmware SHALL blink the blue status LED at **3 Hz** with approximately 50% duty cycle.

#### Scenario: AP mode active
- **WHEN** the device is in SoftAP recovery mode
- **THEN** the blue LED blinks at 3 Hz

#### Scenario: Leave AP mode
- **WHEN** SoftAP recovery mode ends
- **THEN** the 3 Hz SoftAP blink stops

### Requirement: RGB red on MQTT failure in Wi-Fi mode
In Wi‑Fi mode, while the MQTT client is not connected, the firmware SHALL drive the onboard RGB LED (GPIO8) solid **red**. The RGB LED SHALL turn off when MQTT connects, and SHALL remain off in Zigbee mode and when MQTT is connected.

#### Scenario: MQTT disconnected
- **WHEN** Wi‑Fi mode is active and MQTT is not connected
- **THEN** the RGB LED shows solid red

#### Scenario: MQTT connected
- **WHEN** Wi‑Fi mode is active and MQTT becomes connected
- **THEN** the RGB LED is off

#### Scenario: Zigbee mode
- **WHEN** Zigbee mode is active
- **THEN** the RGB LED is not used for MQTT-failure red (remains off for this indication)
