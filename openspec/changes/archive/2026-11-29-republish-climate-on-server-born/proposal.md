## Why

When the Zigbee/MQTT host restarts and announces itself on the server-born topic, climate devices must immediately republish current temperature and humidity so the host can rebuild state. Interval and min-change gates would otherwise suppress that refresh.

## What Changes

- On MQTT message to `topicToListenServerWasBorn` with payload `online`, clear climate publish gates and republish current T/RH on the next dispatch (ignoring min interval / min change).
- Wire PubSubClient callback from `main` into `MqttClient::onMessage` (no static instance pointer).

## Capabilities

### Modified Capabilities

- `climate-mqtt-reporting`: add server-born forced republish of current climate values

## Impact

- `src/MqttClient.cpp` / `src/MqttClient.h`: message handling and gate reset
- `src/main.cpp`: callback binding
