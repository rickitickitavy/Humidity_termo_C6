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
    static void formatMacColon(const uint8_t macBytes[6], char *out, size_t outLen);

    String getTextErrorStatus();
    String recoveryApSsid(const String &deviceName) const;
public:
    WiFiController(SettingsManager* settingsManager);

    /** STA interface MAC as AA:BB:CC:DD:EE:FF (empty until radio STA is up). */
    static String staMacAddress();
};

extern WiFiController* wiFiController;
#endif //EFLAMEESP8266_WIFICONTROLLER_H
