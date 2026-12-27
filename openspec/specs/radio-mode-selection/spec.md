# radio-mode-selection Specification

## Purpose

Select Wi‑Fi/MQTT versus Zigbee at boot from GPIO2, open Zigbee pairing from GPIO1, and allow a temporary ZCL-driven switch to Wi‑Fi that lasts only until the next reboot.

## Requirements

### Requirement: GPIO2 selects Wi-Fi or Zigbee at boot
At boot the firmware SHALL read GPIO2 configured with internal pulldown and SHALL start exactly one transport: High selects the Zigbee path; Low selects the existing Wi‑Fi + MQTT path. Outside an active UI-initiated Zigbee pairing session (see UI pair requirement), the firmware SHALL NOT run Wi‑Fi/MQTT and Zigbee stacks concurrently in the same boot.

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

### Requirement: Temporary UI switch to Zigbee until reboot
When the operator confirms **Switch to zigbee** on the web console while Wi‑Fi mode is active, the firmware SHALL switch to Zigbee without opening pairing using a one-shot non-persistent boot override, starting Zigbee through the normal boot path. If previously paired, it SHALL load the saved network and channel and reconnect to that network. The override SHALL be cleared during that boot so the next reboot selects mode from GPIO2 again (no sticky NVS override).

#### Scenario: Confirmed switch while Wi-Fi boot
- **WHEN** Switch to zigbee is confirmed while Wi‑Fi/MQTT is the active transport
- **THEN** Wi‑Fi/MQTT stops and Zigbee runs for this boot without opening pairing

#### Scenario: Reconnect after UI switch
- **WHEN** Switch to zigbee is confirmed on a previously paired device without a pairing reset
- **THEN** Wi‑Fi releases the shared radio and Zigbee rejoins the previously paired network without entering pairing

#### Scenario: Next reboot follows pin after UI Zigbee switch
- **WHEN** the device reboots after a UI switch to Zigbee and GPIO2 is Low
- **THEN** the firmware starts Wi‑Fi/MQTT again (not Zigbee)

### Requirement: UI pair with zigbee router
When the operator confirms **Pair with zigbee router**, the firmware SHALL ensure Wi‑Fi is running (start it if needed regardless of the current transport), SHALL start the Zigbee stack if it is not already running, and SHALL enter Zigbee pairing. After pairing completes, the firmware SHALL remain in Zigbee for the remainder of this boot. The next reboot SHALL select mode from GPIO2 again (no sticky NVS override).

#### Scenario: Confirm pair from Wi-Fi mode
- **WHEN** Pair with zigbee router is confirmed while Wi‑Fi/MQTT is active
- **THEN** Wi‑Fi stays available, Zigbee starts, and pairing opens

#### Scenario: Confirm pair while already in Zigbee
- **WHEN** Pair with zigbee router is confirmed while Zigbee is already active and Wi‑Fi is not
- **THEN** Wi‑Fi is started, Zigbee remains active, and pairing opens

#### Scenario: After pairing stay Zigbee
- **WHEN** UI-initiated pairing completes successfully
- **THEN** the device remains in Zigbee mode until reboot

#### Scenario: Next reboot follows pin after UI pair
- **WHEN** the device reboots after a UI pair session and GPIO2 is Low
- **THEN** the firmware starts Wi‑Fi/MQTT (not Zigbee)
