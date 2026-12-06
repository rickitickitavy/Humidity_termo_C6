# Spec Delta

## MODIFIED Requirements

### Requirement: GPIO2 selects Wi-Fi or Zigbee at boot
At boot the firmware SHALL read GPIO2 configured with internal pulldown and SHALL start exactly one transport: High selects the Zigbee path; Low selects the existing Wi‑Fi + MQTT path. Outside an active UI-initiated Zigbee pairing session (see UI pair requirement), the firmware SHALL NOT run Wi‑Fi/MQTT and Zigbee stacks concurrently in the same boot.

#### Scenario: Pin High selects Zigbee
- **WHEN** GPIO2 reads High at boot
- **THEN** the firmware starts Zigbee and does not start Wi‑Fi/MQTT for that boot

#### Scenario: Pin Low selects Wi-Fi
- **WHEN** GPIO2 reads Low at boot (including floating with pulldown)
- **THEN** the firmware starts Wi‑Fi and MQTT using the existing work mode and does not start Zigbee

## ADDED Requirements

### Requirement: Temporary UI switch to Zigbee until reboot
When the operator confirms **Switch to zigbee** on the web console while Wi‑Fi mode is active, the firmware SHALL stop the Wi‑Fi/MQTT path and SHALL start Zigbee for the remainder of this boot without entering pairing. The next reboot SHALL select mode from GPIO2 again (no sticky NVS override).

#### Scenario: Confirmed switch while Wi-Fi boot
- **WHEN** Switch to zigbee is confirmed while Wi‑Fi/MQTT is the active transport
- **THEN** Wi‑Fi/MQTT stops and Zigbee runs for this boot without opening pairing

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
