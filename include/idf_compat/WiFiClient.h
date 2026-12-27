#pragma once

#include "Arduino.h"
#include "WiFi.h"

// Minimal placeholder for the legacy Arduino WiFiClient dependency of
// MqttClient; MQTT transport is implemented by PubSubClient over esp-mqtt.
class WiFiClient {
public:
    WiFiClient() = default;
};
