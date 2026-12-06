#pragma once

#include <Arduino.h>

class ZigbeeClimateController {
public:
    using SwitchToWifiCallback = void (*)();

    bool begin(SwitchToWifiCallback onSwitchToWifi);
    void update();
    void stop();
    void startPairing();
    bool isStarted() const;
    bool isPairingActive() const;

private:
    SwitchToWifiCallback switchToWifiCallback = nullptr;
    bool started = false;
    bool pairingActive = false;
    unsigned long lastReportMs = 0;

    void feedSensorValues();
    void requestPairing();
    void refreshPairingState(unsigned long nowMs);
};

extern ZigbeeClimateController zigbeeClimateController;
