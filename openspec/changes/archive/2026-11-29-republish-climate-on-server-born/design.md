## Context

Climate publishes are gated by min report interval and min change. MQTT reconnect already resets those gates; server rebirth did not.

## Approach

1. Subscribe remains on `topicToListenServerWasBorn`.
2. Instance `onMessage` (bound from `main`) matches that topic; when payload (trimmed, lowercased) is `online`, set `temperaturePublishedOnce` / `humidityPublishedOnce` to false.
3. The same `dispatch` turn then runs `publishClimateReports()` after `client->loop()`, so both quantities publish if a valid reading exists — without waiting for interval or delta.

## Decisions

- Match pressure-controller: require payload `online` (host born announce uses that string).
- Do not publish inside the MQTT callback; gate reset + existing publish path keeps STA/MQTT checks intact.
