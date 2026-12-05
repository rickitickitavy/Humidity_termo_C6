//
// Created by dsporykhin on 19.04.20.
//

#include "WebServerController.h"
#include "SettingsManager.h"

#ifndef EFLAMEESP8266_WIFICONTROLLER_H
#define EFLAMEESP8266_WIFICONTROLLER_H


class WiFiController {
private:
    SettingsManager* settingsManager;
    WebServerController* serverController;

    static char staMacColon[18];
    static bool staMacCaptured;

    void init();
    void stopStationBeforeAp();
    void startRecoveryAp(const String &deviceName);
    void applyStaRadio();
    void captureStaMac();
    bool waitForStaConnection(unsigned long timeoutMs);
    bool staLinkUp() const;
    void attemptStaReconnect();
    void onStaLinkRestored(bool rebindHttp);
    static void formatMacColon(const uint8_t macBytes[6], char *out, size_t outLen);

    String getTextErrorStatus();
    String recoveryApSsid(const String &deviceName) const;

    bool staWasConnected = false;
    bool pendingHttpRebind = false;
    unsigned long lastStaReconnectAttemptMs = 0;
    static constexpr unsigned long kStaReconnectIntervalMs = 5000UL;

public:
    WiFiController(SettingsManager* settingsManager);

    /** Poll STA drop/reconnect and rebind AsyncWebServer when the link returns. */
    void update();

    /** STA interface MAC as AA:BB:CC:DD:EE:FF (empty until radio STA is up). */
    static String staMacAddress();
};

extern WiFiController* wiFiController;
#endif //EFLAMEESP8266_WIFICONTROLLER_H
