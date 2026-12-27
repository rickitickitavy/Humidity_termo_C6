#pragma once

// NVS-backed EEPROM emulation matching Arduino-ESP32 EEPROM storage layout
// (namespace "eeprom", key "eeprom") so existing saved device settings survive
// the framework migration.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <nvs.h>

class EepromClass {
public:
    bool begin(size_t size) {
        if (size == 0) {
            return false;
        }
        if (_data != nullptr) {
            end();
        }
        esp_err_t err = nvs_open("eeprom", NVS_READWRITE, &_handle);
        if (err != ESP_OK) {
            return false;
        }
        _opened = true;
        _size = size;
        _data = (uint8_t *)malloc(size);
        if (_data == nullptr) {
            nvs_close(_handle);
            _handle = 0;
            _opened = false;
            _size = 0;
            return false;
        }
        memset(_data, 0xFF, size);
        size_t stored = 0;
        err = nvs_get_blob(_handle, "eeprom", nullptr, &stored);
        if (err == ESP_OK && stored > 0) {
            size_t toRead = stored < size ? stored : size;
            if (toRead > 0) {
                nvs_get_blob(_handle, "eeprom", _data, &toRead);
            }
            if (stored > size) {
                nvs_set_blob(_handle, "eeprom", _data, size);
                nvs_commit(_handle);
            }
        } else if (err == ESP_ERR_NVS_NOT_FOUND) {
            nvs_set_blob(_handle, "eeprom", _data, size);
            nvs_commit(_handle);
        } else if (err != ESP_OK) {
            free(_data);
            _data = nullptr;
            nvs_close(_handle);
            _handle = 0;
            _opened = false;
            _size = 0;
            return false;
        }
        _dirty = false;
        return true;
    }

    uint8_t read(int address) const {
        if (_data == nullptr || address < 0 || (size_t)address >= _size) {
            return 0;
        }
        return _data[address];
    }

    void write(int address, uint8_t value) {
        if (_data == nullptr || address < 0 || (size_t)address >= _size) {
            return;
        }
        if (_data[address] != value) {
            _data[address] = value;
            _dirty = true;
        }
    }

    bool commit() {
        if (!_dirty || !_opened || _data == nullptr) {
            return true;
        }
        if (nvs_set_blob(_handle, "eeprom", _data, _size) != ESP_OK) {
            return false;
        }
        if (nvs_commit(_handle) != ESP_OK) {
            return false;
        }
        _dirty = false;
        return true;
    }

    void end() {
        if (!_opened) {
            return;
        }
        commit();
        if (_data != nullptr) {
            free(_data);
            _data = nullptr;
        }
        nvs_close(_handle);
        _handle = 0;
        _opened = false;
        _size = 0;
        _dirty = false;
    }

    ~EepromClass() {
        end();
    }

private:
    nvs_handle_t _handle = 0;
    uint8_t *_data = nullptr;
    size_t _size = 0;
    bool _dirty = false;
    bool _opened = false;
};

inline EepromClass EEPROM;
