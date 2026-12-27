#pragma once

#include "Arduino.h"
#include "esp_wifi.h"

#ifndef WIFI_OFF
#define WIFI_OFF WIFI_MODE_NULL
#endif
#ifndef WIFI_STA
#define WIFI_STA WIFI_MODE_STA
#endif
#ifndef WIFI_AP
#define WIFI_AP WIFI_MODE_AP
#endif
#ifndef WIFI_AP_STA
#define WIFI_AP_STA WIFI_MODE_APSTA
#endif

enum wl_status_t {
    WL_IDLE_STATUS = 0,
    WL_NO_SSID_AVAIL = 1,
    WL_SCAN_COMPLETED = 2,
    WL_CONNECTED = 3,
    WL_CONNECT_FAILED = 4,
    WL_CONNECTION_LOST = 5,
    WL_DISCONNECTED = 6
};

// Arduino-style power names mapped to IDF 0.25 dBm units (for esp_wifi_set_max_tx_power).
#ifndef WIFI_POWER_8_5dBm
#define WIFI_POWER_8_5dBm 34
#endif
#ifndef WIFI_POWER_19_5dBm
#define WIFI_POWER_19_5dBm 78
#endif
#ifndef WIFI_POWER_21dBm
#define WIFI_POWER_21dBm 84
#endif

class IPAddress {
public:
    IPAddress() {
        memset(octets, 0, sizeof(octets));
    }

    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
        octets[0] = a;
        octets[1] = b;
        octets[2] = c;
        octets[3] = d;
    }

    explicit IPAddress(uint32_t address) {
        octets[0] = (uint8_t)(address & 0xFF);
        octets[1] = (uint8_t)((address >> 8) & 0xFF);
        octets[2] = (uint8_t)((address >> 16) & 0xFF);
        octets[3] = (uint8_t)((address >> 24) & 0xFF);
    }

    uint8_t operator[](int index) const {
        if (index < 0 || index > 3) {
            return 0;
        }
        return octets[index];
    }

    uint8_t &operator[](int index) {
        static uint8_t sink = 0;
        if (index < 0 || index > 3) {
            return sink;
        }
        return octets[index];
    }

    bool fromString(const char *text) {
        if (text == nullptr) {
            return false;
        }
        unsigned a = 0;
        unsigned b = 0;
        unsigned c = 0;
        unsigned d = 0;
        if (sscanf(text, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) {
            return false;
        }
        if (a > 255 || b > 255 || c > 255 || d > 255) {
            return false;
        }
        octets[0] = (uint8_t)a;
        octets[1] = (uint8_t)b;
        octets[2] = (uint8_t)c;
        octets[3] = (uint8_t)d;
        return true;
    }

    String toString() const {
        char tmp[16];
        snprintf(tmp, sizeof(tmp), "%u.%u.%u.%u", octets[0], octets[1], octets[2], octets[3]);
        return String(tmp);
    }

    operator uint32_t() const {
        return (uint32_t)octets[0]
            | ((uint32_t)octets[1] << 8)
            | ((uint32_t)octets[2] << 16)
            | ((uint32_t)octets[3] << 24);
    }

    bool operator==(const IPAddress &other) const {
        return memcmp(octets, other.octets, sizeof(octets)) == 0;
    }

    bool operator!=(const IPAddress &other) const {
        return !(*this == other);
    }

    uint8_t octets[4];
};

class WiFiClass {
public:
    WiFiClass();

    bool mode(wifi_mode_t nextMode);
    wifi_mode_t getMode();
    void persistent(bool) {}
    wl_status_t status();
    bool isConnected();
    IPAddress localIP();
    IPAddress softAPIP();
    bool softAPConfig(IPAddress local, IPAddress gateway, IPAddress subnet);
    bool softAP(const char *ssid, const char *password = nullptr, int channel = 1,
                int ssidHidden = 0, int maxConnection = 4);
    String softAPmacAddress();
    String macAddress();
    bool setHostname(const char *name);
    String getHostname();
    bool setSleep(bool enable);
    bool setTxPower(int power);
    bool setAutoReconnect(bool enable);
    bool setScanMethod(wifi_scan_method_t method);
    bool setSortMethod(wifi_sort_method_t method);

    int16_t scanNetworks(bool async = false, bool showHidden = false, bool passive = false,
                         uint32_t maxMsPerChannel = 300);
    String SSID(uint8_t networkItem);
    int32_t RSSI(uint8_t networkItem);
    int32_t channel(uint8_t networkItem);
    uint8_t *BSSID(uint8_t networkItem);
    int32_t RSSI();
    void scanDelete();

    wl_status_t begin(const char *ssid, const char *passphrase = nullptr,
                      int32_t channel = 0, const uint8_t *bssid = nullptr);
    bool disconnect(bool wifioff = false, bool eraseap = false, uint32_t timeout = 0);
};

extern WiFiClass WiFi;
