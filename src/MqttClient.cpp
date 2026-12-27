//
// Created by dsporykhin on 14.02.21.
//

#include "MqttClient.h"
#include "Logger.h"
#include "Defines.h"
#include "DeviceIdentity.h"
#include "StatusLed.h"
#include "Whtm03Sensor.h"
#include <cmath>
#include <cstdio>
#include <WiFi.h>

namespace {
constexpr uint16_t kZigbeeClusterTemperature = 0x0402;
constexpr uint16_t kZigbeeClusterHumidity = 0x0405;
constexpr uint16_t kZigbeeAttrMeasuredValue = 0x0000;
constexpr uint8_t kClimateEndpoint = 1;
}

MqttClient::MqttClient(GlobalSettings *settings) {
    this->settings = settings;

    this->server = String(settings->mqttServer);
    this->port = settings->mqttPort;

    espClient = new WiFiClient();
    client = new PubSubClient(*espClient);
    client->setServer(server.c_str(), port);

    lastReconnectTime = 0;
    lastCheckTime = 0;
}

MqttClient::~MqttClient() {
    if (client != nullptr) {
        delete client;
        client = nullptr;
    }
    if (espClient != nullptr) {
        delete espClient;
        espClient = nullptr;
    }
}

void MqttClient::setMessageCallback(MessageCallback callback) {
    if (client != nullptr && callback != nullptr) {
        client->setCallback(callback);
    }
}

bool MqttClient::isConnected() const {
    return client != nullptr && client->connected();
}

String MqttClient::topicWithDeviceName(const char *topicPrefix) const {
    return String(topicPrefix) + "/" + String(settings->mqttDeviceName);
}

String MqttClient::stateTopic() const {
    // STATE topic = settings prefix + "/" + device name.
    return topicWithDeviceName(settings->topicTheDeviceState);
}

String MqttClient::commandTopic() const {
    return topicWithDeviceName(settings->topicToListenCommands);
}

String MqttClient::deviceReadyTopic() const {
    return topicWithDeviceName(settings->topicTheDeviceIsAlive);
}

String MqttClient::buildClimatePayload(uint16_t clusterId, uint16_t valueHundredths) const {
    char payload[80];
    snprintf(
        payload,
        sizeof(payload),
        "cl=0x%04X,attr=0x%04X,val=0x%04X,ep=%u",
        (unsigned)clusterId,
        (unsigned)kZigbeeAttrMeasuredValue,
        (unsigned)valueHundredths,
        (unsigned)kClimateEndpoint
    );
    return String(payload);
}

bool MqttClient::shouldPublish(
    bool publishedOnce,
    unsigned long lastPublishMs,
    float lastPublishedValue,
    float currentValue
) const {
    if (!publishedOnce) {
        return true;
    }
    const unsigned long intervalMs = (unsigned long)settings->minReportIntervalSec * 1000UL;
    if ((millis() - lastPublishMs) < intervalMs) {
        return false;
    }
    return fabsf(currentValue - lastPublishedValue) + 1e-6f >= settings->minChangeToReport;
}

void MqttClient::publishClimateReports() {
    if (!WiFi.isConnected() || !client->connected()) {
        return;
    }
    if (!whtm03Sensor.hasValidReading()) {
        return;
    }

    const String topic = stateTopic();
    const float temperatureC = whtm03Sensor.temperatureC();
    const float humidityPct = whtm03Sensor.humidityPct();

    if (shouldPublish(
            temperaturePublishedOnce,
            lastTemperaturePublishMs,
            lastPublishedTemperatureC,
            temperatureC
        )) {
        const int16_t tempHundredths = (int16_t)lroundf(temperatureC * 100.0f);
        const String payload = buildClimatePayload(
            kZigbeeClusterTemperature,
            (uint16_t)tempHundredths
        );
        if (client->publish(topic.c_str(), payload.c_str())) {
            LOGGER.info("MQTT climate T -> " + topic + " : " + payload);
            temperaturePublishedOnce = true;
            lastPublishedTemperatureC = temperatureC;
            lastTemperaturePublishMs = millis();
            statusLed.pulseActivity();
        }
    }

    if (shouldPublish(
            humidityPublishedOnce,
            lastHumidityPublishMs,
            lastPublishedHumidityPct,
            humidityPct
        )) {
        long humidityHundredthsLong = lroundf(humidityPct * 100.0f);
        if (humidityHundredthsLong < 0) {
            humidityHundredthsLong = 0;
        }
        if (humidityHundredthsLong > 65535) {
            humidityHundredthsLong = 65535;
        }
        const String payload = buildClimatePayload(
            kZigbeeClusterHumidity,
            (uint16_t)humidityHundredthsLong
        );
        if (client->publish(topic.c_str(), payload.c_str())) {
            LOGGER.info("MQTT climate RH -> " + topic + " : " + payload);
            humidityPublishedOnce = true;
            lastPublishedHumidityPct = humidityPct;
            lastHumidityPublishMs = millis();
            statusLed.pulseActivity();
        }
    }
}

void MqttClient::publishHomeAssistantDiscovery() {
    if (homeAssistantDiscoveryPublished || client == nullptr || !client->connected()) {
        return;
    }

    const String deviceName = String(settings->mqttDeviceName);
    const String state = stateTopic();
    const String uniquePrefix = deviceName;
    const String deviceJson =
        String("{\"identifiers\":[\"") + deviceName + "\"],"
        + "\"name\":\"" + deviceName + "\","
        + "\"manufacturer\":\"" + DeviceIdentity::kManufacturer + "\","
        + "\"model\":\"" + DeviceIdentity::kModel + "\","
        + "\"suggested_area\":\"climate\"}";

    const String tempTopic = String("homeassistant/sensor/") + uniquePrefix + "_temperature/config";
    const String humTopic = String("homeassistant/sensor/") + uniquePrefix + "_humidity/config";

    const String tempPayload =
        String("{\"name\":\"Temperature\",\"uniq_id\":\"") + uniquePrefix + "_temperature\","
        + "\"stat_t\":\"" + state + "\","
        + "\"dev_cla\":\"" + DeviceIdentity::kHaDeviceClassTemperature + "\","
        + "\"unit_of_meas\":\"°C\","
        + "\"val_tpl\":\"{{ value }}\","
        + "\"dev\":" + deviceJson + "}";

    const String humPayload =
        String("{\"name\":\"Humidity\",\"uniq_id\":\"") + uniquePrefix + "_humidity\","
        + "\"stat_t\":\"" + state + "\","
        + "\"dev_cla\":\"" + DeviceIdentity::kHaDeviceClassHumidity + "\","
        + "\"unit_of_meas\":\"%\","
        + "\"val_tpl\":\"{{ value }}\","
        + "\"dev\":" + deviceJson + "}";

    const bool tempOk = client->publish(tempTopic.c_str(), tempPayload.c_str(), true);
    const bool humOk = client->publish(humTopic.c_str(), humPayload.c_str(), true);
    if (tempOk && humOk) {
        homeAssistantDiscoveryPublished = true;
        statusLed.pulseActivity();
        LOGGER.info("MQTT Home Assistant discovery published");
    } else {
        LOGGER.error("MQTT Home Assistant discovery publish failed");
    }
}

void MqttClient::checkConnection() {
    if ((lastCheckTime == 0)
        || ((millis() - lastCheckTime) > 100)) {
        lastCheckTime = millis();
        // SoftAP-only / no STA: do not hammer the broker and flood the log.
        if (!WiFi.isConnected()) {
            return;
        }
        if ((!client->connected()) &&
            ((millis() - lastReconnectTime > settings->mqttReconnectIntervalMs) || (lastReconnectTime == 0))) {
            lastReconnectTime = millis();
            reconnect();
        }
    }
}

void MqttClient::reconnect() {
    if (!client->connected()) {
        LOGGER.info("Attempting MQTT connection...");
        // Attempt to connect
        String deviceInputTopic = String(settings->mqttDeviceName) + "/" + String(settings->mqttDeviceName);
        bool connected = false;
        if (settings->mqttUsername[0] != '\0') {
            LOGGER.info("   MQTT connecting with username");
            connected = client->connect(
                deviceInputTopic.c_str(),
                settings->mqttUsername,
                settings->mqttPassword
            );
        } else {
            connected = client->connect(deviceInputTopic.c_str());
        }
        if (connected) {

            LOGGER.info("   MQTT connected.");

            const String topicToListenCommand = commandTopic();
            const String topicDeviceReady = deviceReadyTopic();

            // Once connected, publish an announcement...
            LOGGER.info("       MQTT notifying the server the device is ready to topic '" + topicDeviceReady + "'");
            client->publish(topicDeviceReady.c_str(), settings->mqttDeviceName);

            // ... and resubscribe
            LOGGER.info("       Subscribing to '" + topicToListenCommand + "' ...");
            LOGGER.info(client->subscribe(topicToListenCommand.c_str())
                        ? "         subscribed."
                        : "         NOT subscribed.");

            LOGGER.info("       Subscribing to '" + String(settings->topicToListenServerWasBorn) + "' ...");
            LOGGER.info(client->subscribe(settings->topicToListenServerWasBorn)
                        ? "         subscribed."
                        : "         NOT subscribed.");

            // Allow initial climate publishes after (re)connect.
            temperaturePublishedOnce = false;
            humidityPublishedOnce = false;
            homeAssistantDiscoveryPublished = false;
            publishHomeAssistantDiscovery();
        } else {
            LOGGER.error("connection failed, state=" + String(client->state()));
        }
    }
}

void MqttClient::handleMessage(const String &topic, const String &payload) {
    if (topic != String(settings->topicToListenServerWasBorn)) {
        return;
    }

    String status = payload;
    status.trim();
    status.toLowerCase();
    LOGGER.info("MQTT server was born");
    if (status != "online") {
        return;
    }

    // Server rebirth: republish current climate now, ignoring min interval / min change.
    LOGGER.info("MQTT server was born (online) — republishing climate");
    temperaturePublishedOnce = false;
    humidityPublishedOnce = false;
}

void MqttClient::onMessage(char *topic, byte *payload, unsigned int length) {
    char *data = (char *)malloc(length + 1);
    if (data == nullptr) {
        return;
    }
    memcpy(data, payload, length);
    data[length] = 0;
    String text = String(data);
    free(data);

    LOGGER.info("Message arrived");
    LOGGER.info(topic);
    LOGGER.info(text);

    handleMessage(String(topic), text);
}

void MqttClient::dispatch() {
    checkConnection();
    const bool connected = client != nullptr && client->connected();
    statusLed.setMqttFailed(WiFi.isConnected() && !connected);
    if (connected) {
        if (!wasConnected) {
            publishHomeAssistantDiscovery();
        }
        client->loop();
        publishClimateReports();
    }
    wasConnected = connected;
}
