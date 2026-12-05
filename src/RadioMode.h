#pragma once

enum class TransportMode {
    WifiMqtt,
    Zigbee
};

class RadioMode {
public:
    void beginPins();
    TransportMode readBootMode() const;
    bool pairingHoldActive(unsigned long nowMs);
    void resetPairingHold();

private:
    unsigned long pairingHighSinceMs = 0;
    bool pairingLatched = false;
};

extern RadioMode radioMode;
