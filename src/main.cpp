//
// Created by dsporykhin on 13.02.21.
//
#include <Arduino.h>
#include <WiFi.h>
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "WiFiController.h"
#include "MqttClient.h"
#include "WebServerController.h"
#include "Whtm03Sensor.h"
#include "RadioMode.h"
#include "RadioUiHandoff.h"
#include "StatusLed.h"
#include "ZigbeeClimateController.h"
#include "Defines.h"
#include "Logger.h"

unsigned long lastWork;

SettingsManager *settingsManager = nullptr;
WiFiController *wiFiController = nullptr;
MqttClient *mqtt = nullptr;

TransportMode activeTransport = TransportMode::WifiMqtt;
bool wifiPathStarted = false;
volatile bool pendingSwitchToWifi = false;
volatile bool pendingUiSwitchToZigbee = false;
volatile bool pendingUiPairZigbee = false;
bool uiPairKeepWifiUntilJoin = false;

namespace {
constexpr uint32_t kUiForceZigbeeMagic = 0x5A474231u;  // "ZGB1"
RTC_NOINIT_ATTR volatile uint32_t s_uiForceZigbeeMagic;
RTC_NOINIT_ATTR volatile uint32_t s_uiForceZigbeeMagicInv;

bool consumeUiForceZigbeeBoot() {
    const bool armed = (s_uiForceZigbeeMagic == kUiForceZigbeeMagic)
        && (s_uiForceZigbeeMagicInv == ~kUiForceZigbeeMagic);
    if (armed) {
        s_uiForceZigbeeMagic = 0;
        s_uiForceZigbeeMagicInv = 0;
    }
    return armed;
}

void rebootIntoZigbeeBootPath() {
    s_uiForceZigbeeMagic = kUiForceZigbeeMagic;
    s_uiForceZigbeeMagicInv = ~kUiForceZigbeeMagic;
    ESP.restart();
}
}  // namespace

void onMqttMessage(char *topic, byte *payload, unsigned int length) {
    if (mqtt != nullptr) {
        mqtt->onMessage(topic, payload, length);
        statusLed.pulseActivity();
    }
}

void startWifiMqttPath() {
    if (wifiPathStarted) {
        return;
    }
    if (settingsManager == nullptr) {
        settingsManager = new SettingsManager();
    }
    wiFiController = new WiFiController(settingsManager);
    LOGGER.info("WiFi controller started");

    mqtt = new MqttClient(settingsManager->getSettings());
    mqtt->setMessageCallback(onMqttMessage);
    LOGGER.info("MQTT client started");

    statusLed.setMqttFailed(true);
    wifiPathStarted = true;
    activeTransport = TransportMode::WifiMqtt;
}

void stopWifiMqttPath() {
    if (!wifiPathStarted) {
        return;
    }
    LOGGER.info("Stopping Wi-Fi/MQTT path");
    if (mqtt != nullptr) {
        delete mqtt;
        mqtt = nullptr;
    }
    if (wiFiController != nullptr) {
        delete wiFiController;
        wiFiController = nullptr;
    }
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    wifiPathStarted = false;
    uiPairKeepWifiUntilJoin = false;
}

void onZigbeeSwitchToWifi() {
    pendingSwitchToWifi = true;
}

bool startZigbeePath() {
    statusLed.setMqttFailed(false);
    if (!zigbeeClimateController.begin(onZigbeeSwitchToWifi)) {
        LOGGER.error("Zigbee start failed");
        return false;
    }
    activeTransport = TransportMode::Zigbee;
    return true;
}

RadioUiRequestStatus radioUiRequestSwitchToZigbee() {
    if (activeTransport == TransportMode::Zigbee && zigbeeClimateController.isStarted()) {
        return RadioUiRequestStatus::AlreadyZigbee;
    }
    if (pendingUiSwitchToZigbee || pendingUiPairZigbee || pendingSwitchToWifi) {
        return RadioUiRequestStatus::Busy;
    }
    pendingUiSwitchToZigbee = true;
    return RadioUiRequestStatus::Accepted;
}

RadioUiRequestStatus radioUiRequestPairZigbee() {
    if (pendingUiSwitchToZigbee || pendingUiPairZigbee || pendingSwitchToWifi) {
        return RadioUiRequestStatus::Busy;
    }
    pendingUiPairZigbee = true;
    return RadioUiRequestStatus::Accepted;
}

TransportMode radioUiActiveTransport() {
    return activeTransport;
}

bool radioUiMqttConnected() {
    return mqtt != nullptr && mqtt->isConnected();
}

void setup(){
#ifdef CON_DEBUG
    delay(500);

    Serial.begin(115200);
    Serial.println("--- Starting ");

    LOGGER.info("Started UART at 115200");
#endif
    LOGGER.info("Starting...");
    LOGGER.info(String("Firmware ") + FIRMWARE_VERSION_STR);

    radioMode.beginPins();
    statusLed.begin();

    settingsManager = new SettingsManager();
    LOGGER.info("Setting manager started");

    whtm03Sensor.begin();
    LOGGER.info("WHTM-03 sensor started");

    activeTransport = radioMode.readBootMode();
    const bool uiForcedZigbeeBoot = consumeUiForceZigbeeBoot();
    if (uiForcedZigbeeBoot) {
        LOGGER.info("UI one-shot boot override: using Zigbee boot path (saved network/channel)");
        activeTransport = TransportMode::Zigbee;
    }
    if (activeTransport == TransportMode::WifiMqtt) {
        LOGGER.info("GPIO2 Low — Wi-Fi/MQTT mode");
        startWifiMqttPath();
    } else {
        LOGGER.info(
            uiForcedZigbeeBoot ? "Starting Zigbee via one-shot boot override" : "GPIO2 High — Zigbee router mode"
        );
        if (!startZigbeePath()) {
            LOGGER.error("Zigbee start failed — falling back to Wi-Fi/MQTT for this boot");
            startWifiMqttPath();
        }
    }

    lastWork = millis();
    LOGGER.info("all done");
}


void loop(){
    statusLed.update();

    if (pendingSwitchToWifi) {
        pendingSwitchToWifi = false;
        LOGGER.info("Switching from Zigbee to Wi-Fi/MQTT for this boot");
        uiPairKeepWifiUntilJoin = false;
        zigbeeClimateController.stop();
        delay(200);
        startWifiMqttPath();
    }

    if (pendingUiSwitchToZigbee) {
        pendingUiSwitchToZigbee = false;
        LOGGER.info("UI switch to Zigbee — one-shot reboot into normal Zigbee boot path");
        uiPairKeepWifiUntilJoin = false;
        rebootIntoZigbeeBootPath();
        return;
    }

    if (pendingUiPairZigbee) {
        pendingUiPairZigbee = false;
        LOGGER.info("UI pair with Zigbee router");
        if (!wifiPathStarted) {
            startWifiMqttPath();
        }
        if (!zigbeeClimateController.isStarted()) {
            if (!startZigbeePath()) {
                LOGGER.error("UI pair — Zigbee start failed");
            } else {
                uiPairKeepWifiUntilJoin = true;
                zigbeeClimateController.startPairing();
            }
        } else {
            activeTransport = TransportMode::Zigbee;
            uiPairKeepWifiUntilJoin = true;
            zigbeeClimateController.startPairing();
        }
    }

    if (uiPairKeepWifiUntilJoin && zigbeeClimateController.isStarted()
        && !zigbeeClimateController.isPairingActive()) {
        LOGGER.info("UI pair join done — stopping Wi-Fi, staying Zigbee until reboot");
        stopWifiMqttPath();
        activeTransport = TransportMode::Zigbee;
    }

    if (zigbeeClimateController.isStarted()) {
        zigbeeClimateController.update();
    }

    if (activeTransport == TransportMode::Zigbee && !wifiPathStarted) {
        if (!zigbeeClimateController.isPairingActive()) {
            whtm03Sensor.update();
        }
        return;
    }

    if (activeTransport == TransportMode::Zigbee && wifiPathStarted) {
        // Concurrent UI-pair window: keep Wi-Fi/console alive until join.
        if (!zigbeeClimateController.isPairingActive()) {
            whtm03Sensor.update();
        }
        if (wiFiController != nullptr) {
            wiFiController->update();
        }
        return;
    }

    whtm03Sensor.update();

    // STA reconnect/HTTP rebind only in Wi-Fi/MQTT mode — never while Zigbee owns the radio.
    if (activeTransport == TransportMode::WifiMqtt && wiFiController != nullptr) {
        wiFiController->update();
    }

    if (mqtt != nullptr) {
        mqtt->dispatch();
    }
}

extern "C" void app_main(void) {
    esp_err_t nvsErr = nvs_flash_init();
    if (nvsErr == ESP_ERR_NVS_NO_FREE_PAGES || nvsErr == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvsErr = nvs_flash_init();
    }
    if (nvsErr != ESP_OK) {
        LOGGER.error(String("NVS init failed: ") + String((int)nvsErr));
    }
    setup();
    while (true) {
        loop();
        delay(1);
    }
}
