#pragma once

#include <stdint.h>
#include "OneWire.h"

typedef uint8_t DeviceAddress[8];

class DallasTemperature {
public:
    DallasTemperature() = default;
    explicit DallasTemperature(OneWire *wire) : wire_(wire) {}

    void setOneWire(OneWire *wire) {
        wire_ = wire;
        deviceCount_ = 0;
        bitResolution_ = 12;
        waitForConversion_ = true;
    }

    void begin();
    uint8_t getDeviceCount() const { return deviceCount_; }
    bool getAddress(uint8_t *address, uint8_t index) const;

    void setWaitForConversion(bool wait) { waitForConversion_ = wait; }
    bool getWaitForConversion() const { return waitForConversion_; }
    void setResolution(uint8_t bits);
    uint8_t getResolution() const { return bitResolution_; }
    unsigned int millisToWaitForConversion(uint8_t bits) const;

    bool requestTemperatures();
    float getTempCByIndex(uint8_t index);
    float getTempC(const uint8_t *address);

private:
    bool validFamily(const uint8_t *address) const;
    uint8_t readScratchpad(const uint8_t *address, uint8_t *data, uint8_t len = 9);

    OneWire *wire_ = nullptr;
    uint8_t addresses_[4][8] = {};
    uint8_t deviceCount_ = 0;
    uint8_t bitResolution_ = 12;
    bool waitForConversion_ = true;
};
