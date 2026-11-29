## ADDED Requirements

### Requirement: Republish climate on server born
When MQTT is connected and a valid climate reading exists, the firmware SHALL treat a message on `topicToListenServerWasBorn` with payload `online` as a forced republish trigger: it SHALL publish current temperature and humidity on the device state topic path without requiring min report interval or min change since the last publish.

#### Scenario: Server born online
- **WHEN** the device receives an MQTT message on the configured server-born topic with payload `online` and has a valid sensor reading
- **THEN** the firmware publishes both temperature and humidity climate messages on the next climate publish pass, ignoring min interval and min change gates

#### Scenario: Non-online born payload
- **WHEN** the device receives a message on the server-born topic whose payload is not `online`
- **THEN** the firmware does not clear the climate publish gates for that message
