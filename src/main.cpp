//
// Created by dsporykhin on 13.02.21.
//
#include <Arduino.h>
#include <ArduinoOTA.h>
#include "WiFiController.h"
#include "MqttClient.h"
#include "WebServerController.h"
#include "Whtm03Sensor.h"

unsigned long lastWork;

SettingsManager *settingsManager;
WiFiController *wiFiController;
MqttClient *mqtt;

void onMqttMessage(char *topic, byte *payload, unsigned int length) {
    if (mqtt != nullptr) {
        mqtt->onMessage(topic, payload, length);
    }
}

void setup(){
#ifdef CON_DEBUG
    delay(500);

    Serial.begin(115200);
    Serial.println("--- Starting ");

    LOGGER.info("Started UART at 115200");
#endif
    LOGGER.info("Starting...");

    settingsManager = new SettingsManager();
    LOGGER.info("Setting manager started");

    wiFiController = new WiFiController(settingsManager);
    LOGGER.info("WiFi controller started");

    whtm03Sensor.begin();
    LOGGER.info("WHTM-03 sensor started");

    ArduinoOTA.begin();
    LOGGER.info("OTA started");

    mqtt = new MqttClient(settingsManager->getSettings());
    mqtt->setMessageCallback(onMqttMessage);
    LOGGER.info("MQTT client started");

    lastWork = millis();
    LOGGER.info("all done");
}


void loop(){
    whtm03Sensor.update();
    if (!WebServerController::isHttpUploadInProgress()) {
        ArduinoOTA.handle();
    }
    mqtt->dispatch();
}
