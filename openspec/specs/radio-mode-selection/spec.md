# radio-mode-selection Specification

## Purpose

Select Wi‑Fi/MQTT versus Zigbee at boot from GPIO2, open Zigbee pairing from GPIO1, and allow a temporary ZCL-driven switch to Wi‑Fi that lasts only until the next reboot.

## Requirements

### Requirement: GPIO2 selects Wi-Fi or Zigbee at boot
At boot the firmware SHALL read GPIO2 configured with internal pulldown and SHALL start exactly one transport: High selects the Zigbee path; Low selects the existing Wi‑Fi + MQTT path. The firmware SHALL NOT run Wi‑Fi/MQTT and Zigbee stacks concurrently in the same boot.

#### Scenario: Pin High selects Zigbee
- **WHEN** GPIO2 reads High at boot
- **THEN** the firmware starts Zigbee and does not start Wi‑Fi/MQTT for that boot

#### Scenario: Pin Low selects Wi-Fi
- **WHEN** GPIO2 reads Low at boot (including floating with pulldown)
- **THEN** the firmware starts Wi‑Fi and MQTT using the existing work mode and does not start Zigbee

### Requirement: GPIO1 hold opens Zigbee pairing
While the device is in Zigbee mode, the firmware SHALL treat GPIO1 (internal pulldown) held High for at least 5 continuous seconds as a pairing request and SHALL enter Zigbee pairing/open-network mode.

#### Scenario: Five-second High
- **WHEN** GPIO1 remains High for 5 seconds while Zigbee mode is active
- **THEN** the firmware enters pairing mode

#### Scenario: Brief High ignored
- **WHEN** GPIO1 is High for less than 5 seconds
- **THEN** the firmware does not enter pairing mode from that hold

### Requirement: Temporary ZCL switch to Wi-Fi until reboot
When a valid ZCL “switch to Wi‑Fi” command is received while Zigbee mode is active, the firmware SHALL stop Zigbee and SHALL start the existing Wi‑Fi + MQTT work mode for the remainder of this boot only. The next reboot SHALL select mode from GPIO2 again (no sticky NVS override).

#### Scenario: Command during Zigbee boot
- **WHEN** the ZCL switch-to-Wi‑Fi command is accepted in Zigbee mode
- **THEN** Zigbee is stopped and Wi‑Fi/MQTT runs like GPIO2 Low for this boot only

#### Scenario: Next reboot follows pin
- **WHEN** the device reboots after a temporary ZCL Wi‑Fi switch and GPIO2 is High
- **THEN** the firmware starts Zigbee again (not Wi‑Fi)
