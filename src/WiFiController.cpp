//
// Created by dsporykhin on 19.04.20.
//

#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <cstdio>
#include <cstring>
#include "WiFiController.h"
#include "Defines.h"
#include "Logger.h"
#include "StatusLed.h"

char WiFiController::staMacColon[18] = "";
bool WiFiController::staMacCaptured = false;

WiFiController::WiFiController(SettingsManager *settingsManager) {
    this->settingsManager = settingsManager;
    this->serverController = nullptr;
    init();
}

String WiFiController::staMacAddress() {
    return String(staMacColon);
}

void WiFiController::formatMacColon(const uint8_t macBytes[6], char *out, size_t outLen) {
    snprintf(
        out,
        outLen,
        "%02X:%02X:%02X:%02X:%02X:%02X",
        macBytes[0],
        macBytes[1],
        macBytes[2],
        macBytes[3],
        macBytes[4],
        macBytes[5]
    );
}

void WiFiController::captureStaMac() {
    // Authoritative Wi-Fi Station MAC from eFuse (ESP_MAC_WIFI_STA).
    // Do NOT use WiFi.macAddress() / softAPmacAddress() here:
    // - WiFi.macAddress() reads the STA netif and returns 00:00… when STA netif is down (AP-only).
    // - softAPmacAddress() is SoftAP MAC (base STA MAC with last octet +1).
    uint8_t macBytes[6] = {0, 0, 0, 0, 0, 0};
    const esp_err_t err = esp_read_mac(macBytes, ESP_MAC_WIFI_STA);
    if (err != ESP_OK) {
        LOGGER.error("esp_read_mac(ESP_MAC_WIFI_STA) failed: " + String(err));
        staMacColon[0] = '\0';
        staMacCaptured = false;
        return;
    }
    formatMacColon(macBytes, staMacColon, sizeof(staMacColon));
    staMacCaptured = true;
    LOGGER.info("STA MAC (efuse ESP_MAC_WIFI_STA) " + String(staMacColon));

    // Cross-check live STA interface MAC while station mode is up.
    if (WiFi.getMode() == WIFI_STA || WiFi.getMode() == WIFI_AP_STA) {
        uint8_t ifMac[6] = {0, 0, 0, 0, 0, 0};
        if (esp_wifi_get_mac(WIFI_IF_STA, ifMac) == ESP_OK) {
            char ifMacColon[18] = "";
            formatMacColon(ifMac, ifMacColon, sizeof(ifMacColon));
            LOGGER.info("STA MAC (WIFI_IF_STA) " + String(ifMacColon));
            if (memcmp(macBytes, ifMac, 6) != 0) {
                LOGGER.error("STA efuse MAC != WIFI_IF_STA MAC — using efuse value");
            }
        }
    }
}

String WiFiController::getTextErrorStatus() {
    switch (WiFi.status()) {
        case WL_CONNECTED:
            return "   WL_CONNECTED";
        case WL_NO_SSID_AVAIL:
            return "   WL_NO_SSID_AVAIL";
        case WL_CONNECT_FAILED:
            return "   WL_CONNECT_FAILED";
        case WL_IDLE_STATUS:
            return "   WL_IDLE_STATUS";
        case WL_CONNECTION_LOST:
            return "   WL_CONNECTION_LOST";
        case WL_DISCONNECTED:
            return "   WL_DISCONNECTED";
        default:
            return "   WL_UNKNOWN";
    }
}

void WiFiController::stopStationBeforeAp() {
    const wifi_mode_t currentMode = WiFi.getMode();
    if (currentMode != WIFI_STA && currentMode != WIFI_AP_STA) {
        return;
    }
    LOGGER.info("Stopping STA before AP");
    WiFi.disconnect(false, false, 2000);
    delay(200);
    WiFi.mode(WIFI_OFF);
    delay(400);
}

String WiFiController::recoveryApSsid(const String &deviceName) const {
    String dashedMac = String(staMacColon);
    dashedMac.replace(':', '-');
    if (dashedMac.isEmpty()) {
        dashedMac = "00-00-00-00-00-00";
    }
    const String suffix = String("-") + dashedMac;
    String prefix = deviceName;
    const size_t maxSsidLen = 32;
    if (prefix.length() + suffix.length() > maxSsidLen) {
        prefix = prefix.substring(0, maxSsidLen - suffix.length());
    }
    return prefix + suffix;
}

void WiFiController::startRecoveryAp(const String &deviceName) {
    LOGGER.error("Not connected. " + getTextErrorStatus() + ". Switching to AP mode...");
    // STA MAC from eFuse — valid even after station teardown.
    if (!staMacCaptured) {
        captureStaMac();
    }
    const String apSsid = recoveryApSsid(deviceName);
    stopStationBeforeAp();

    WiFi.mode(WIFI_AP);
    delay(200);
    esp_wifi_set_ps(WIFI_PS_NONE);
    const uint8_t apProtocol = WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N;
    if (esp_wifi_set_protocol(WIFI_IF_AP, apProtocol) != ESP_OK) {
        LOGGER.error("AP protocol 11b/g/n failed");
    }

    WiFi.setHostname(deviceName.c_str());
    WiFi.softAPConfig(IPAddress(192, 168, 0, 1), IPAddress(192, 168, 0, 1),
                      IPAddress(255, 255, 255, 0));
    const bool apOk = WiFi.softAP(apSsid.c_str(), "00000000", 6, 0, 4);
    if (apOk) {
        WiFi.setTxPower(WIFI_POWER_8_5dBm);
        statusLed.setSoftApActive(true);
        LOGGER.info("AP SSID " + apSsid + " IP " + WiFi.softAPIP().toString());
        LOGGER.info("STA MAC (in SSID / whitelist) " + String(staMacColon));
        LOGGER.info("SoftAP MAC (on-air BSSID, NOT STA) " + WiFi.softAPmacAddress());
    } else {
        statusLed.setSoftApActive(false);
        LOGGER.error("softAP FAILED");
    }
}

void WiFiController::applyStaRadio() {
    WiFi.setSleep(false);
    esp_wifi_set_ps(WIFI_PS_NONE);
    WiFi.setTxPower(WIFI_POWER_21dBm);
    esp_wifi_set_max_tx_power(84);
}

bool WiFiController::waitForStaConnection(unsigned long timeoutMs) {
    const unsigned long startedAt = millis();
    wl_status_t lastStatus = WL_IDLE_STATUS;
    while (!WiFi.isConnected() && (millis() - startedAt < timeoutMs)) {
        const wl_status_t status = WiFi.status();
        if (status != lastStatus) {
            lastStatus = status;
            LOGGER.info("WiFi status:" + getTextErrorStatus());
        }
        delay(100);
    }
    return staLinkUp();
}

bool WiFiController::staLinkUp() const {
    return WiFi.isConnected() && (WiFi.localIP() != IPAddress(0, 0, 0, 0));
}

void WiFiController::onStaLinkRestored(bool rebindHttp) {
    applyStaRadio();
    statusLed.setSoftApActive(false);
    LOGGER.info(
        "STA restored. IP " + WiFi.localIP().toString() + ", RSSI " + String(WiFi.RSSI()) + " dBm"
    );
    if (rebindHttp && serverController != nullptr) {
        // AsyncWebServer listen socket does not follow STA netif reconnect by itself.
        serverController->rebind();
    }
    pendingHttpRebind = false;
    staWasConnected = true;
}

void WiFiController::attemptStaReconnect() {
    GlobalSettings *settings = settingsManager->getSettings();
    if (settings == nullptr) {
        return;
    }
    const String targetSsid = String(settings->network.ssid);
    LOGGER.info("STA reconnect attempt for '" + targetSsid + "'");
    // Keep credentials; do not erase AP/STA config while reconnecting.
    WiFi.disconnect(false, false, 1000);
    delay(200);
    if (WiFi.getMode() != WIFI_STA) {
        WiFi.mode(WIFI_STA);
        delay(100);
    }
    WiFi.setHostname(String(settings->mqttDeviceName).c_str());
    WiFi.begin(targetSsid.c_str(), settings->network.password);
    applyStaRadio();
}

void WiFiController::update() {
    if (WebServerController::isHttpUploadInProgress()) {
        return;
    }

    // Reconnect/rebind only for Wi-Fi STA (router client). SoftAP recovery is untouched.
    if (WiFi.getMode() != WIFI_STA) {
        return;
    }

    if (staLinkUp()) {
        if (!staWasConnected || pendingHttpRebind) {
            const bool needsHttpRebind = pendingHttpRebind;
            onStaLinkRestored(needsHttpRebind);
        }
        return;
    }

    if (staWasConnected) {
        LOGGER.warning("STA link lost (" + getTextErrorStatus() + ")");
        staWasConnected = false;
        pendingHttpRebind = true;
    }

    const unsigned long nowMs = millis();
    if ((lastStaReconnectAttemptMs != 0)
        && ((nowMs - lastStaReconnectAttemptMs) < kStaReconnectIntervalMs)) {
        return;
    }
    lastStaReconnectAttemptMs = nowMs;
    attemptStaReconnect();
}

void WiFiController::init() {
    GlobalSettings *settings = settingsManager->getSettings();
    String deviceName = String(settings->mqttDeviceName);

    LOGGER.info("Configuring WiFi if needed...");

    if ((String(WiFi.getHostname()) != deviceName)
            || (WiFi.getMode() != WIFI_STA)) {

        LOGGER.info("Configuring WiFi...");

        WiFi.persistent(false);
        // Warm boot can leave C6 RF wedged; power radio down before STA join.
        WiFi.mode(WIFI_OFF);
        delay(800);

        WiFi.mode(WIFI_STA);
        delay(200);
        WiFi.setSleep(false);
        WiFi.setAutoReconnect(false);
        // Hostname after STA, before begin — otherwise DHCP omits the name
        WiFi.setHostname(deviceName.c_str());
        captureStaMac();

        wifi_country_t country;
        memset(&country, 0, sizeof(country));
        country.cc[0] = '0';
        country.cc[1] = '1';
        country.schan = 1;
        country.nchan = 13;
        country.max_tx_power = 20;
        country.policy = WIFI_COUNTRY_POLICY_MANUAL;
        esp_wifi_set_country(&country);
        WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
        WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

        const String targetSsid = String(settings->network.ssid);
        LOGGER.info("STA scanning 2.4 GHz for '" + targetSsid + "'");
        const int16_t foundCount = WiFi.scanNetworks(false, true, false, 300);
        int matchIndex = -1;
        int32_t bestRssi = -127;
        uint8_t matchBssid[6] = {0, 0, 0, 0, 0, 0};
        int32_t matchChannel = 0;
        if (foundCount <= 0) {
            LOGGER.warning("STA scan found no networks");
        }
        for (int16_t networkIndex = 0; networkIndex < foundCount; networkIndex++) {
            const String seenSsid = WiFi.SSID(networkIndex);
            const int32_t seenRssi = WiFi.RSSI(networkIndex);
            LOGGER.info(
                "STA saw " + seenSsid + " ch " + String(WiFi.channel(networkIndex))
                    + " RSSI " + String(seenRssi)
            );
            if (seenSsid == targetSsid && seenRssi > bestRssi) {
                bestRssi = seenRssi;
                matchIndex = networkIndex;
                matchChannel = WiFi.channel(networkIndex);
                const uint8_t *bssidPtr = WiFi.BSSID(networkIndex);
                if (bssidPtr != nullptr) {
                    memcpy(matchBssid, bssidPtr, sizeof(matchBssid));
                }
            }
        }
        WiFi.scanDelete();

        bool connected = false;
        if (matchIndex >= 0) {
            char routerBssidColon[18] = "";
            formatMacColon(matchBssid, routerBssidColon, sizeof(routerBssidColon));
            LOGGER.info(
                "STA joining '" + targetSsid + "' on ch " + String(matchChannel)
                    + " RSSI " + String(bestRssi) + " router BSSID " + String(routerBssidColon)
            );
            WiFi.begin(
                targetSsid.c_str(),
                settings->network.password,
                matchChannel,
                matchBssid
            );
            applyStaRadio();
            connected = waitForStaConnection(12000);
            if (!connected) {
                LOGGER.warning("STA BSSID-locked join failed; retry without BSSID lock");
                WiFi.disconnect(false, false, 2000);
                delay(200);
                WiFi.begin(targetSsid.c_str(), settings->network.password);
                applyStaRadio();
                connected = waitForStaConnection(12000);
            }
        } else {
            LOGGER.warning("STA target not in 2.4 GHz scan; trying begin");
            WiFi.begin(targetSsid.c_str(), settings->network.password);
            applyStaRadio();
            connected = waitForStaConnection(15000);
        }

        if (!connected) {
            startRecoveryAp(deviceName);
            staWasConnected = false;
            pendingHttpRebind = false;
        } else {
            statusLed.setSoftApActive(false);
            Serial.println("Connected to router.");
            Serial.println("local IP " + WiFi.localIP().toString());
            Serial.println("hostname " + deviceName);
            LOGGER.info(
                "STA ready. IP " + WiFi.localIP().toString() + ", RSSI " + String(WiFi.RSSI())
                    + " dBm"
            );
            LOGGER.info("STA MAC " + String(staMacColon));
            staWasConnected = true;
            pendingHttpRebind = false;
        }

        LOGGER.info("IP " + (WiFi.getMode() == WIFI_AP ? WiFi.softAPIP() : WiFi.localIP()).toString());
        LOGGER.info("WiFi current state: " + String(WiFi.getMode()));
    } else if (!staMacCaptured) {
        captureStaMac();
        if (staLinkUp()) {
            staWasConnected = true;
            pendingHttpRebind = false;
        }
    }

    serverController = new WebServerController(settingsManager);
}
