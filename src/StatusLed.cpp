#include "StatusLed.h"
#include "pins.h"

StatusLed statusLed;

void StatusLed::begin() {
    pinMode(kBlueStatusLedPin, OUTPUT);
    applyBlue(false);
    applyRgbRed(false);
    patternStartedMs = millis();
}

void StatusLed::setSoftApActive(bool active) {
    softApActive = active;
}

void StatusLed::setPairingActive(bool active) {
    pairingActive = active;
}

void StatusLed::setMqttFailed(bool failed) {
    mqttFailed = failed;
}

void StatusLed::pulseActivity() {
    activityUntilMs = millis() + 100UL;
}

void StatusLed::applyBlue(bool on) {
    if (blueOn == on) {
        return;
    }
    blueOn = on;
    digitalWrite(kBlueStatusLedPin, on ? HIGH : LOW);
}

void StatusLed::applyRgbRed(bool on) {
    if (on) {
        rgbLedWrite(kRgbLedPin, 255, 0, 0);
    } else {
        rgbLedWrite(kRgbLedPin, 0, 0, 0);
    }
}

void StatusLed::driveIdleOrActivity(unsigned long nowMs) {
    if (nowMs < activityUntilMs) {
        applyBlue(true);
        return;
    }
    applyBlue(false);
}

void StatusLed::update() {
    const unsigned long nowMs = millis();
    applyRgbRed(mqttFailed);

    // SoftAP 3 Hz > pairing 1 Hz > activity / off
    if (softApActive) {
        // 3 Hz ~50% => 166 ms half-period
        const unsigned long phase = (nowMs - patternStartedMs) % 333UL;
        applyBlue(phase < 166UL);
        return;
    }
    if (pairingActive) {
        // 1 Hz ~50% => 500 ms half-period
        const unsigned long phase = (nowMs - patternStartedMs) % 1000UL;
        applyBlue(phase < 500UL);
        return;
    }
    driveIdleOrActivity(nowMs);
}
