#pragma once

// Minimal Arduino Preferences API over ESP-IDF NVS (namespaces/keys unchanged).

#include <stdint.h>
#include <nvs.h>

class Preferences {
public:
    bool begin(const char *name, bool readOnly = false) {
        end();
        const esp_err_t err = nvs_open(name, readOnly ? NVS_READONLY : NVS_READWRITE, &handle_);
        opened_ = (err == ESP_OK);
        return opened_;
    }

    void end() {
        if (opened_) {
            nvs_close(handle_);
            handle_ = 0;
            opened_ = false;
        }
    }

    bool getBool(const char *key, bool defaultValue = false) {
        uint8_t value = defaultValue ? 1 : 0;
        if (!opened_) {
            return defaultValue;
        }
        if (nvs_get_u8(handle_, key, &value) != ESP_OK) {
            return defaultValue;
        }
        return value != 0;
    }

    size_t putBool(const char *key, bool value) {
        if (!opened_) {
            return 0;
        }
        if (nvs_set_u8(handle_, key, value ? 1 : 0) != ESP_OK) {
            return 0;
        }
        nvs_commit(handle_);
        return 1;
    }

    uint8_t getUChar(const char *key, uint8_t defaultValue = 0) {
        uint8_t value = defaultValue;
        if (!opened_) {
            return defaultValue;
        }
        if (nvs_get_u8(handle_, key, &value) != ESP_OK) {
            return defaultValue;
        }
        return value;
    }

    size_t putUChar(const char *key, uint8_t value) {
        if (!opened_) {
            return 0;
        }
        if (nvs_set_u8(handle_, key, value) != ESP_OK) {
            return 0;
        }
        nvs_commit(handle_);
        return 1;
    }

private:
    nvs_handle_t handle_ = 0;
    bool opened_ = false;
};
