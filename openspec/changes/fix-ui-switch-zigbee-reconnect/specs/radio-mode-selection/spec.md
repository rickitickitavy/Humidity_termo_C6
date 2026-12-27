# Spec Delta

## MODIFIED Requirements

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
