# Spec Delta

## ADDED Requirements

### Requirement: Wi-Fi mode keeps existing MQTT climate path
When the device is in Wi‑Fi mode (GPIO2 High at boot, or after a temporary ZCL switch to Wi‑Fi), the firmware SHALL keep the existing climate MQTT publish behavior: zigbee2mqtt-compatible `cl`/`attr`/`val`/`ep` attribute-report bodies, min interval and min change gates, and server-born forced republish. Zigbee mode SHALL NOT replace or remove this Wi‑Fi MQTT path.

#### Scenario: GPIO2 High unchanged
- **WHEN** GPIO2 is High at boot and MQTT is connected with a valid reading
- **THEN** temperature and humidity are published on the device state topic using the existing attribute-report payload format

#### Scenario: After temporary ZCL Wi-Fi switch
- **WHEN** the device has switched from Zigbee to Wi‑Fi for this boot and MQTT is connected with a valid reading
- **THEN** climate MQTT publishes use the same path and payload format as a normal Wi‑Fi boot
