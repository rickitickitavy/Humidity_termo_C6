# Spec Delta

## ADDED Requirements

### Requirement: Previously paired network rejoin after UI switch
When the operator switches from Wi‑Fi to Zigbee via the web console on a previously paired device, the firmware SHALL preserve and load the saved Zigbee network and its paired channel through the normal Zigbee boot path, without opening pairing. Climate reporting SHALL resume only after the Zigbee stack reports connection to that network.

#### Scenario: Rejoin saved network after UI switch
- **WHEN** Switch to zigbee is confirmed on a previously paired device
- **THEN** saved Zigbee credentials and paired channel are preserved, the device rejoins that network, and pairing is not opened

#### Scenario: Reporting resumes after rejoin
- **WHEN** the previously paired network rejoin completes after the UI switch
- **THEN** climate sampling and temperature/humidity reporting resume
