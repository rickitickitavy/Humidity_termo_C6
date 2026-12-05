#include "RadioMode.h"
#include <Arduino.h>
#include "pins.h"

RadioMode radioMode;

void RadioMode::beginPins() {
    pinMode(kRadioModePin, INPUT_PULLDOWN);
    pinMode(kZigbeePairingPin, INPUT_PULLDOWN);
    pairingHighSinceMs = 0;
    pairingLatched = false;
}

TransportMode RadioMode::readBootMode() const {
    // High = Wi-Fi/MQTT, Low (pulldown default) = Zigbee
    return digitalRead(kRadioModePin) == HIGH ? TransportMode::WifiMqtt : TransportMode::Zigbee;
}

bool RadioMode::pairingHoldActive(unsigned long nowMs) {
    if (digitalRead(kZigbeePairingPin) != HIGH) {
        pairingHighSinceMs = 0;
        pairingLatched = false;
        return false;
    }
    if (pairingHighSinceMs == 0) {
        pairingHighSinceMs = nowMs;
        return false;
    }
    if (!pairingLatched && (nowMs - pairingHighSinceMs) >= 5000UL) {
        pairingLatched = true;
        return true;
    }
    return false;
}

void RadioMode::resetPairingHold() {
    pairingHighSinceMs = 0;
    pairingLatched = false;
}
