#include "Arduino.h"
#include "OneWire.h"
#include "DallasTemperature.h"

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {
portMUX_TYPE s_oneWireMux = portMUX_INITIALIZER_UNLOCKED;
constexpr uint8_t kCmdConvertT = 0x44;
constexpr uint8_t kCmdReadScratchpad = 0xBE;
constexpr uint8_t kCmdWriteScratchpad = 0x4E;
constexpr uint8_t kCmdSkipRom = 0xCC;
constexpr uint8_t kCmdSearchRom = 0xF0;
constexpr uint8_t kDallasDisconnected = 0x7F;  // raw placeholder marker

void busLow(uint8_t pin) {
    gpio_set_level(static_cast<gpio_num_t>(pin), 0);
    gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_OUTPUT);
}

void busRelease(uint8_t pin) {
    gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_INPUT);
}

void delayUs(uint32_t us) {
    esp_rom_delay_us(us);
}
}  // namespace

void OneWire::begin(uint8_t pin) {
    pin_ = pin;
    reset_search();
    gpio_reset_pin(static_cast<gpio_num_t>(pin_));
    gpio_set_pull_mode(static_cast<gpio_num_t>(pin_), GPIO_PULLUP_ONLY);
    gpio_set_direction(static_cast<gpio_num_t>(pin_), GPIO_MODE_INPUT);
}

uint8_t OneWire::reset() {
    portENTER_CRITICAL(&s_oneWireMux);
    busLow(pin_);
    delayUs(480);
    busRelease(pin_);
    delayUs(70);
    const uint8_t presence = gpio_get_level(static_cast<gpio_num_t>(pin_)) ? 0 : 1;
    delayUs(410);
    portEXIT_CRITICAL(&s_oneWireMux);
    return presence;
}

void OneWire::write_bit(uint8_t value) {
    portENTER_CRITICAL(&s_oneWireMux);
    if (value) {
        busLow(pin_);
        delayUs(6);
        busRelease(pin_);
        delayUs(64);
    } else {
        busLow(pin_);
        delayUs(60);
        busRelease(pin_);
        delayUs(10);
    }
    portEXIT_CRITICAL(&s_oneWireMux);
}

uint8_t OneWire::read_bit() {
    portENTER_CRITICAL(&s_oneWireMux);
    busLow(pin_);
    delayUs(3);
    busRelease(pin_);
    delayUs(10);
    const uint8_t value = gpio_get_level(static_cast<gpio_num_t>(pin_)) ? 1 : 0;
    delayUs(53);
    portEXIT_CRITICAL(&s_oneWireMux);
    return value;
}

void OneWire::write(uint8_t value, uint8_t /*power*/) {
    for (uint8_t bit = 0; bit < 8; ++bit) {
        write_bit((value >> bit) & 1);
    }
}

uint8_t OneWire::read() {
    uint8_t value = 0;
    for (uint8_t bit = 0; bit < 8; ++bit) {
        value |= (uint8_t)(read_bit() << bit);
    }
    return value;
}

void OneWire::select(const uint8_t rom[8]) {
    write(0x55);
    for (uint8_t i = 0; i < 8; ++i) {
        write(rom[i]);
    }
}

void OneWire::skip() {
    write(kCmdSkipRom);
}

void OneWire::write_bytes(const uint8_t *buf, uint16_t count, bool power) {
    for (uint16_t i = 0; i < count; ++i) {
        write(buf[i]);
    }
    (void)power;
}

void OneWire::read_bytes(uint8_t *buf, uint16_t count) {
    for (uint16_t i = 0; i < count; ++i) {
        buf[i] = read();
    }
}

void OneWire::depower() {
    busRelease(pin_);
}

void OneWire::reset_search() {
    memset(romNo_, 0, sizeof(romNo_));
    lastDiscrepancy_ = 0;
    lastFamilyDiscrepancy_ = 0;
    lastDeviceFlag_ = false;
}

bool OneWire::search(uint8_t *newAddr, bool search_mode) {
    uint8_t id_bit_number = 1;
    uint8_t last_zero = 0;
    uint8_t rom_byte_number = 0;
    uint8_t search_result = 0;
    uint8_t rom_byte_mask = 1;

    if (!search_mode) {
        if (lastDeviceFlag_) {
            reset_search();
            return false;
        }
        if (!reset()) {
            lastDiscrepancy_ = 0;
            lastDeviceFlag_ = true;
            return false;
        }
        write(kCmdSearchRom);
    }

    do {
        const uint8_t id_bit = read_bit();
        const uint8_t cmp_id_bit = read_bit();
        if (id_bit && cmp_id_bit) {
            break;
        }
        uint8_t search_direction;
        if (id_bit != cmp_id_bit) {
            search_direction = id_bit;
        } else {
            if (id_bit_number < lastDiscrepancy_) {
                search_direction = (romNo_[rom_byte_number] & rom_byte_mask) ? 1 : 0;
            } else {
                search_direction = (id_bit_number == lastDiscrepancy_) ? 1 : 0;
            }
            if (search_direction == 0) {
                last_zero = id_bit_number;
                if (last_zero < 9) {
                    lastFamilyDiscrepancy_ = last_zero;
                }
            }
        }
        if (search_direction) {
            romNo_[rom_byte_number] |= rom_byte_mask;
        } else {
            romNo_[rom_byte_number] &= (uint8_t)~rom_byte_mask;
        }
        write_bit(search_direction);
        id_bit_number++;
        rom_byte_mask <<= 1;
        if (rom_byte_mask == 0) {
            rom_byte_number++;
            rom_byte_mask = 1;
        }
    } while (rom_byte_number < 8);

    if (id_bit_number >= 65) {
        lastDiscrepancy_ = last_zero;
        if (lastDiscrepancy_ == 0) {
            lastDeviceFlag_ = true;
        }
        search_result = 1;
    }
    if (search_result && newAddr != nullptr) {
        memcpy(newAddr, romNo_, 8);
    }
    return search_result != 0;
}

uint8_t OneWire::crc8(const uint8_t *addr, uint8_t len) {
    uint8_t crc = 0;
    for (uint8_t i = 0; i < len; ++i) {
        uint8_t inbyte = addr[i];
        for (uint8_t j = 0; j < 8; ++j) {
            const uint8_t mix = (crc ^ inbyte) & 0x01;
            crc >>= 1;
            if (mix) {
                crc ^= 0x8C;
            }
            inbyte >>= 1;
        }
    }
    return crc;
}

bool DallasTemperature::validFamily(const uint8_t *address) const {
    switch (address[0]) {
    case 0x10:
    case 0x22:
    case 0x28:
    case 0x3B:
    case 0x42:
        return true;
    default:
        return false;
    }
}

void DallasTemperature::begin() {
    deviceCount_ = 0;
    if (wire_ == nullptr) {
        return;
    }
    wire_->reset_search();
    uint8_t address[8];
    while (deviceCount_ < 4 && wire_->search(address)) {
        if (!validFamily(address)) {
            continue;
        }
        if (OneWire::crc8(address, 7) != address[7]) {
            continue;
        }
        memcpy(addresses_[deviceCount_], address, 8);
        deviceCount_++;
    }
}

bool DallasTemperature::getAddress(uint8_t *address, uint8_t index) const {
    if (address == nullptr || index >= deviceCount_) {
        return false;
    }
    memcpy(address, addresses_[index], 8);
    return true;
}

void DallasTemperature::setResolution(uint8_t bits) {
    if (bits < 9) {
        bits = 9;
    }
    if (bits > 12) {
        bits = 12;
    }
    bitResolution_ = bits;
    if (wire_ == nullptr) {
        return;
    }
    const uint8_t configRegister = (uint8_t)((bits - 9) << 5) | 0x1F;
    for (uint8_t i = 0; i < deviceCount_; ++i) {
        wire_->reset();
        wire_->select(addresses_[i]);
        wire_->write(kCmdWriteScratchpad);
        wire_->write(0x4B);
        wire_->write(0x46);
        wire_->write(configRegister);
    }
}

unsigned int DallasTemperature::millisToWaitForConversion(uint8_t bits) const {
    if (bits < 9) {
        bits = 9;
    }
    if (bits > 12) {
        bits = 12;
    }
    return 750u >> (12 - bits);
}

uint8_t DallasTemperature::readScratchpad(const uint8_t *address, uint8_t *data, uint8_t len) {
    if (wire_ == nullptr || address == nullptr || data == nullptr) {
        return 0;
    }
    wire_->reset();
    wire_->select(address);
    wire_->write(kCmdReadScratchpad);
    for (uint8_t i = 0; i < len; ++i) {
        data[i] = wire_->read();
    }
    return len;
}

bool DallasTemperature::requestTemperatures() {
    if (wire_ == nullptr || deviceCount_ == 0) {
        return false;
    }
    if (!wire_->reset()) {
        return false;
    }
    wire_->skip();
    wire_->write(kCmdConvertT);
    if (waitForConversion_) {
        delay(millisToWaitForConversion(bitResolution_));
    }
    return true;
}

float DallasTemperature::getTempC(const uint8_t *address) {
    if (wire_ == nullptr || address == nullptr) {
        return -127.0f;
    }
    uint8_t scratchpad[9] = {};
    if (readScratchpad(address, scratchpad, 9) != 9) {
        return -127.0f;
    }
    if (OneWire::crc8(scratchpad, 8) != scratchpad[8]) {
        return -127.0f;
    }
    const int16_t raw = (int16_t)(((int16_t)scratchpad[1] << 8) | scratchpad[0]);
    if (raw == (int16_t)0x0550) {
        // Power-on reset value; conversion not ready.
        return -127.0f;
    }
    if (raw <= (int16_t)(-7040)) {
        return -127.0f;
    }
    return (float)raw * 0.0625f;
}

float DallasTemperature::getTempCByIndex(uint8_t index) {
    if (index >= deviceCount_) {
        return -127.0f;
    }
    return getTempC(addresses_[index]);
}
