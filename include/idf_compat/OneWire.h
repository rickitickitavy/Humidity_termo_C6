#pragma once

#include <stdint.h>
#include <string.h>

// Minimal bit-banged 1-Wire master for the DS18B20 on the WHTM-03 module.
class OneWire {
public:
    OneWire() = default;
    explicit OneWire(uint8_t pin) { begin(pin); }

    void begin(uint8_t pin);
    uint8_t reset();
    void select(const uint8_t rom[8]);
    void skip();
    void write_bit(uint8_t value);
    uint8_t read_bit();
    void write(uint8_t value, uint8_t power = 0);
    uint8_t read();
    void write_bytes(const uint8_t *buf, uint16_t count, bool power = false);
    void read_bytes(uint8_t *buf, uint16_t count);
    void depower();

    void reset_search();
    bool search(uint8_t *newAddr, bool search_mode = true);

    static uint8_t crc8(const uint8_t *addr, uint8_t len);

private:
    uint8_t pin_ = 0;
    uint8_t romNo_[8] = {};
    uint8_t lastDiscrepancy_ = 0;
    uint8_t lastFamilyDiscrepancy_ = 0;
    bool lastDeviceFlag_ = false;
};
