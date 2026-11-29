## 1. Server-born climate republish

- [x] 1.1 Bind PubSubClient callback from `main` into `MqttClient::onMessage`
- [x] 1.2 On server-born topic + `online`, clear T/RH publish-once gates so the next `publishClimateReports` ignores interval/change
- [x] 1.3 Verify `pio run -e esp32-c6` succeeds
