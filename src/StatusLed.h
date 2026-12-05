#pragma once

#include <Arduino.h>

class StatusLed {
public:
    void begin();
    void update();

    void setSoftApActive(bool active);
    void setPairingActive(bool active);
    void setMqttFailed(bool failed);
    void pulseActivity();

private:
    bool softApActive = false;
    bool pairingActive = false;
    bool mqttFailed = false;
    bool blueOn = false;
    unsigned long patternStartedMs = 0;
    unsigned long activityUntilMs = 0;

    void applyBlue(bool on);
    void applyRgbRed(bool on);
    void driveIdleOrActivity(unsigned long nowMs);
};

extern StatusLed statusLed;
