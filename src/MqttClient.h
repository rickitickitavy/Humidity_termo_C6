//
// Created by dsporykhin on 14.02.21.
//

#ifndef BASE_ESP8266_MQTT_MQTTCLIENT_H
#define BASE_ESP8266_MQTT_MQTTCLIENT_H

#include <PubSubClient.h>
#include "GlobalSettings.h"
#include <WiFi.h>

class MqttClient {
public:
    using MessageCallback = void (*)(char *topic, byte *payload, unsigned int length);

private:
    int port;
    String server;
    WiFiClient *espClient;
    PubSubClient *client;
    GlobalSettings *settings;
    long lastReconnectTime;
    long lastCheckTime;

    bool temperaturePublishedOnce = false;
    bool humidityPublishedOnce = false;
    float lastPublishedTemperatureC = 0.0f;
    float lastPublishedHumidityPct = 0.0f;
    unsigned long lastTemperaturePublishMs = 0;
    unsigned long lastHumidityPublishMs = 0;
    bool homeAssistantDiscoveryPublished = false;
    bool wasConnected = false;

    void reconnect();
    void checkConnection();
    void handleMessage(const String &topic, const String &payload);
    void publishClimateReports();
    void publishHomeAssistantDiscovery();
    bool shouldPublish(
        bool publishedOnce,
        unsigned long lastPublishMs,
        float lastPublishedValue,
        float currentValue
    ) const;
    String buildClimatePayload(uint16_t clusterId, uint16_t valueHundredths) const;
    String topicWithDeviceName(const char *topicPrefix) const;
    String stateTopic() const;
    String commandTopic() const;
    String deviceReadyTopic() const;

public:
    MqttClient(GlobalSettings *settings);
    ~MqttClient();

    void setMessageCallback(MessageCallback callback);
    void onMessage(char *topic, byte *payload, unsigned int length);

    void dispatch();
    bool isConnected() const;
};


#endif //BASE_ESP8266_MQTT_MQTTCLIENT_H
