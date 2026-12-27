#include "WiFi.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_coexist.h"
#include "soc/soc_caps.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/ip4_addr.h"

#include <stdio.h>
#include <string.h>

namespace {
const char *kTag = "wifi_compat";

constexpr EventBits_t kBitStaStart = BIT0;
constexpr EventBits_t kBitApStart = BIT1;
constexpr EventBits_t kBitAssoc = BIT2;
constexpr EventBits_t kBitGotIp = BIT3;
constexpr EventBits_t kBitDisconnected = BIT4;
constexpr EventBits_t kBitApStarted = BIT5;

bool s_inited = false;
bool s_started = false;
wifi_mode_t s_mode = WIFI_MODE_NULL;
wl_status_t s_status = WL_IDLE_STATUS;
EventGroupHandle_t s_events = nullptr;
esp_netif_t *s_staNetif = nullptr;
esp_netif_t *s_apNetif = nullptr;
String s_hostname;
wifi_scan_method_t s_scanMethod = WIFI_ALL_CHANNEL_SCAN;
wifi_sort_method_t s_sortMethod = WIFI_CONNECT_AP_BY_SIGNAL;
int s_txPower = WIFI_POWER_21dBm;
bool s_sleepEnabled = false;
bool s_autoReconnect = false;
uint8_t s_lastDisconnectReason = 0;
wifi_ap_record_t s_scanResults[24] = {};
uint16_t s_scanCount = 0;
esp_event_handler_instance_t s_wifiHandler = nullptr;
esp_event_handler_instance_t s_ipHandler = nullptr;

void wifiEventHandler(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT) {
        if (id == WIFI_EVENT_STA_START) {
            xEventGroupSetBits(s_events, kBitStaStart);
        } else if (id == WIFI_EVENT_STA_CONNECTED) {
            xEventGroupSetBits(s_events, kBitAssoc);
            xEventGroupClearBits(s_events, kBitDisconnected);
        } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
            const auto *event = static_cast<const wifi_event_sta_disconnected_t *>(data);
            s_lastDisconnectReason = event != nullptr ? event->reason : 0;
            const bool hadIp = (xEventGroupGetBits(s_events) & kBitGotIp) != 0;
            xEventGroupClearBits(s_events, kBitAssoc | kBitGotIp);
            xEventGroupSetBits(s_events, kBitDisconnected);
            if (s_lastDisconnectReason == WIFI_REASON_NO_AP_FOUND) {
                s_status = WL_NO_SSID_AVAIL;
            } else if (s_lastDisconnectReason == WIFI_REASON_AUTH_FAIL
                       || s_lastDisconnectReason == WIFI_REASON_ASSOC_FAIL
                       || s_lastDisconnectReason == WIFI_REASON_HANDSHAKE_TIMEOUT
                       || s_lastDisconnectReason == WIFI_REASON_CONNECTION_FAIL) {
                s_status = WL_CONNECT_FAILED;
            } else if (hadIp) {
                s_status = WL_CONNECTION_LOST;
            } else if (s_status == WL_CONNECTED) {
                s_status = WL_DISCONNECTED;
            }
        } else if (id == WIFI_EVENT_AP_START) {
            xEventGroupSetBits(s_events, kBitApStarted);
        } else if (id == WIFI_EVENT_AP_STOP) {
            xEventGroupClearBits(s_events, kBitApStarted);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_events, kBitGotIp);
        s_status = WL_CONNECTED;
    }
}

bool ensureInit() {
    if (s_inited) {
        return true;
    }
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "esp_netif_init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "event loop: %s", esp_err_to_name(err));
        return false;
    }
    if (s_events == nullptr) {
        s_events = xEventGroupCreate();
        if (s_events == nullptr) {
            ESP_LOGE(kTag, "event group creation failed");
            return false;
        }
    }
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_wifi_init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "esp_wifi_set_storage(RAM): %s", esp_err_to_name(err));
    }
    if (s_staNetif == nullptr) {
        s_staNetif = esp_netif_create_default_wifi_sta();
    }
    if (s_apNetif == nullptr) {
        s_apNetif = esp_netif_create_default_wifi_ap();
    }
    if (s_staNetif == nullptr || s_apNetif == nullptr) {
        ESP_LOGE(kTag, "create default netifs failed");
        return false;
    }
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE && SOC_IEEE802154_SUPPORTED
    // Required for Wi-Fi to get RF airtime after the 802.15.4/Zigbee stack
    // has been initialized. Without this, a post-Zigbee STA scan sees no APs
    // even when the 802.15.4 radio has been disabled. Run once per Wi-Fi init
    // because esp_wifi_deinit() tears down its coexistence integration.
    const esp_err_t coexErr = esp_coex_wifi_i154_enable();
    if (coexErr != ESP_OK) {
        ESP_LOGW(kTag, "esp_coex_wifi_i154_enable: %s", esp_err_to_name(coexErr));
    }
#endif
    if (s_wifiHandler == nullptr) {
        err = esp_event_handler_instance_register(
            WIFI_EVENT, ESP_EVENT_ANY_ID, &wifiEventHandler, nullptr, &s_wifiHandler);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "register WIFI_EVENT handler: %s", esp_err_to_name(err));
        }
    }
    if (s_ipHandler == nullptr) {
        err = esp_event_handler_instance_register(
            IP_EVENT, IP_EVENT_STA_GOT_IP, &wifiEventHandler, nullptr, &s_ipHandler);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "register IP_EVENT handler: %s", esp_err_to_name(err));
        }
    }
    s_started = false;
    s_mode = WIFI_MODE_NULL;
    s_status = WL_IDLE_STATUS;
    s_scanCount = 0;
    s_inited = true;
    ESP_LOGI(kTag, "WiFi driver initialized");
    return true;
}

bool shutdownWifi() {
    if (!s_inited) {
        s_started = false;
        s_mode = WIFI_MODE_NULL;
        return true;
    }
    if (s_started) {
        const esp_err_t stopErr = esp_wifi_stop();
        if (stopErr != ESP_OK && stopErr != ESP_ERR_WIFI_NOT_STARTED) {
            ESP_LOGW(kTag, "esp_wifi_stop: %s", esp_err_to_name(stopErr));
        }
        s_started = false;
    }
    const esp_err_t modeErr = esp_wifi_set_mode(WIFI_MODE_NULL);
    if (modeErr != ESP_OK && modeErr != ESP_ERR_WIFI_NOT_INIT) {
        ESP_LOGW(kTag, "esp_wifi_set_mode(NULL): %s", esp_err_to_name(modeErr));
    }
    s_mode = WIFI_MODE_NULL;
    s_status = WL_DISCONNECTED;
    s_scanCount = 0;
    if (s_events != nullptr) {
        xEventGroupClearBits(s_events, 0xFF);
    }
    if (s_wifiHandler != nullptr) {
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, s_wifiHandler);
        s_wifiHandler = nullptr;
    }
    if (s_ipHandler != nullptr) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, s_ipHandler);
        s_ipHandler = nullptr;
    }
    if (s_staNetif != nullptr) {
        esp_netif_destroy_default_wifi(s_staNetif);
        s_staNetif = nullptr;
    }
    if (s_apNetif != nullptr) {
        esp_netif_destroy_default_wifi(s_apNetif);
        s_apNetif = nullptr;
    }
    const esp_err_t deinitErr = esp_wifi_deinit();
    if (deinitErr != ESP_OK && deinitErr != ESP_ERR_WIFI_NOT_INIT) {
        ESP_LOGW(kTag, "esp_wifi_deinit: %s", esp_err_to_name(deinitErr));
    }
    s_inited = false;
    ESP_LOGI(kTag, "WiFi driver deinitialized");
    return deinitErr == ESP_OK || deinitErr == ESP_ERR_WIFI_NOT_INIT;
}

IPAddress fromEspIp(const esp_ip4_addr_t &address) {
    const uint32_t raw = address.addr;
    return IPAddress(
        (uint8_t)(raw & 0xFF),
        (uint8_t)((raw >> 8) & 0xFF),
        (uint8_t)((raw >> 16) & 0xFF),
        (uint8_t)((raw >> 24) & 0xFF)
    );
}

esp_ip4_addr_t toEspIp(const IPAddress &address) {
    esp_ip4_addr_t ip = {};
    ip.addr = (uint32_t)address;
    return ip;
}

String formatMac(const uint8_t mac[6]) {
    char text[18];
    snprintf(
        text,
        sizeof(text),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        mac[0],
        mac[1],
        mac[2],
        mac[3],
        mac[4],
        mac[5]
    );
    return String(text);
}
}  // namespace

WiFiClass::WiFiClass() = default;

bool WiFiClass::mode(wifi_mode_t nextMode) {
    if (nextMode == WIFI_MODE_NULL) {
        if (!s_inited) {
            s_started = false;
            s_mode = WIFI_MODE_NULL;
            return true;
        }
        return shutdownWifi();
    }
    if (!ensureInit()) {
        return false;
    }
    if (s_mode == nextMode && s_started) {
        return true;
    }
    if (s_started) {
        esp_wifi_stop();
        s_started = false;
        s_mode = WIFI_MODE_NULL;
        xEventGroupClearBits(s_events, 0xFF);
    }
    const esp_err_t err = esp_wifi_set_mode(nextMode);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "set_mode(%d): %s", (int)nextMode, esp_err_to_name(err));
        return false;
    }
    xEventGroupClearBits(s_events, kBitStaStart | kBitApStart | kBitAssoc | kBitGotIp | kBitDisconnected | kBitApStarted);
    const esp_err_t startErr = esp_wifi_start();
    if (startErr != ESP_OK) {
        ESP_LOGE(kTag, "esp_wifi_start: %s", esp_err_to_name(startErr));
        return false;
    }
    s_started = true;
    s_mode = nextMode;
    if (nextMode == WIFI_MODE_STA || nextMode == WIFI_MODE_APSTA) {
        xEventGroupWaitBits(s_events, kBitStaStart, pdFALSE, pdFALSE, pdMS_TO_TICKS(500));
        if (s_txPower > 0) {
            esp_wifi_set_max_tx_power(s_txPower);
        }
        esp_wifi_set_ps(s_sleepEnabled ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    }
    if (nextMode == WIFI_MODE_AP || nextMode == WIFI_MODE_APSTA) {
        xEventGroupWaitBits(s_events, kBitApStarted, pdFALSE, pdFALSE, pdMS_TO_TICKS(500));
    }
    return true;
}

wifi_mode_t WiFiClass::getMode() {
    if (!s_inited) {
        return WIFI_MODE_NULL;
    }
    return s_mode;
}

wl_status_t WiFiClass::status() {
    if (!s_inited) {
        return WL_IDLE_STATUS;
    }
    if (s_status == WL_CONNECTED && s_events != nullptr && (xEventGroupGetBits(s_events) & kBitGotIp) == 0) {
        return WL_DISCONNECTED;
    }
    return s_status;
}

bool WiFiClass::isConnected() {
    return status() == WL_CONNECTED;
}

IPAddress WiFiClass::localIP() {
    if (!ensureInit() || s_staNetif == nullptr) {
        return IPAddress();
    }
    esp_netif_ip_info_t info = {};
    if (esp_netif_get_ip_info(s_staNetif, &info) != ESP_OK) {
        return IPAddress();
    }
    return fromEspIp(info.ip);
}

IPAddress WiFiClass::softAPIP() {
    if (!ensureInit() || s_apNetif == nullptr) {
        return IPAddress();
    }
    esp_netif_ip_info_t info = {};
    if (esp_netif_get_ip_info(s_apNetif, &info) != ESP_OK) {
        return IPAddress();
    }
    return fromEspIp(info.ip);
}

bool WiFiClass::softAPConfig(IPAddress local, IPAddress gateway, IPAddress subnet) {
    if (!ensureInit() || s_apNetif == nullptr) {
        return false;
    }
    esp_netif_dhcps_stop(s_apNetif);
    esp_netif_ip_info_t info = {};
    info.ip = toEspIp(local);
    info.gw = toEspIp(gateway);
    info.netmask = toEspIp(subnet);
    const esp_err_t err = esp_netif_set_ip_info(s_apNetif, &info);
    esp_netif_dhcps_start(s_apNetif);
    return err == ESP_OK;
}

bool WiFiClass::softAP(const char *ssid, const char *password, int channel, int ssidHidden, int maxConnection) {
    if (!ensureInit()) {
        return false;
    }
    if (ssid == nullptr || ssid[0] == '\0') {
        ESP_LOGE(kTag, "softAP: SSID missing");
        return false;
    }
    const size_t ssidLen = strnlen(ssid, sizeof(wifi_ap_config_t::ssid));
    if (ssidLen == 0 || ssidLen > sizeof(wifi_ap_config_t::ssid)) {
        ESP_LOGE(kTag, "softAP: invalid SSID length %u", (unsigned)ssidLen);
        return false;
    }
    const size_t passwordLen = password != nullptr ? strlen(password) : 0;
    if (passwordLen > 0 && (passwordLen < 8 || passwordLen > 63)) {
        ESP_LOGE(kTag, "softAP: invalid password length %u (WPA2 requires 8..63)", (unsigned)passwordLen);
        return false;
    }
    if (s_mode != WIFI_MODE_AP && s_mode != WIFI_MODE_APSTA) {
        if (!mode(WIFI_MODE_AP)) {
            return false;
        }
    }
    wifi_config_t apConfig = {};
    memcpy(apConfig.ap.ssid, ssid, ssidLen);
    apConfig.ap.ssid_len = (uint8_t)ssidLen;
    apConfig.ap.channel = (uint8_t)(channel > 0 ? channel : 1);
    apConfig.ap.ssid_hidden = (uint8_t)(ssidHidden ? 1 : 0);
    apConfig.ap.max_connection = (uint8_t)(maxConnection > 0 ? maxConnection : 4);
    // Match Arduino WiFiAPClass::softAP defaults: CCMP-only WPA2 and 100 TU beacon.
    apConfig.ap.beacon_interval = 100;
    apConfig.ap.dtim_period = 1;
    apConfig.ap.pmf_cfg.capable = false;
    apConfig.ap.pmf_cfg.required = false;
    if (passwordLen > 0) {
        memcpy(apConfig.ap.password, password, passwordLen);
        apConfig.ap.authmode = WIFI_AUTH_WPA2_PSK;
        apConfig.ap.pairwise_cipher = WIFI_CIPHER_TYPE_CCMP;
    } else {
        apConfig.ap.authmode = WIFI_AUTH_OPEN;
        apConfig.ap.pairwise_cipher = WIFI_CIPHER_TYPE_NONE;
    }
    const esp_err_t err = esp_wifi_set_config(WIFI_IF_AP, &apConfig);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "softAP config: %s", esp_err_to_name(err));
        return false;
    }
    wifi_config_t applied = {};
    if (esp_wifi_get_config(WIFI_IF_AP, &applied) == ESP_OK) {
        const size_t appliedPasswordLen = strnlen(
            reinterpret_cast<const char *>(applied.ap.password),
            sizeof(applied.ap.password));
        ESP_LOGI(
            kTag,
            "softAP applied: ssid=%s len=%u authmode=%d cipher=%d pwlen=%u beacon=%u",
            reinterpret_cast<const char *>(applied.ap.ssid),
            (unsigned)applied.ap.ssid_len,
            (int)applied.ap.authmode,
            (int)applied.ap.pairwise_cipher,
            (unsigned)appliedPasswordLen,
            (unsigned)applied.ap.beacon_interval);
    }
    return true;
}

String WiFiClass::softAPmacAddress() {
    if (!ensureInit()) {
        return String();
    }
    uint8_t mac[6] = {};
    if (esp_wifi_get_mac(WIFI_IF_AP, mac) != ESP_OK) {
        esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    }
    return formatMac(mac);
}

String WiFiClass::macAddress() {
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        return String();
    }
    return formatMac(mac);
}

bool WiFiClass::setHostname(const char *name) {
    if (!ensureInit() || name == nullptr) {
        return false;
    }
    s_hostname = String(name);
    if (s_staNetif != nullptr) {
        esp_netif_set_hostname(s_staNetif, name);
    }
    if (s_apNetif != nullptr) {
        esp_netif_set_hostname(s_apNetif, name);
    }
    return true;
}

String WiFiClass::getHostname() {
    return s_hostname;
}

bool WiFiClass::setSleep(bool enable) {
    s_sleepEnabled = enable;
    if (s_started) {
        esp_wifi_set_ps(enable ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    }
    return true;
}

bool WiFiClass::setTxPower(int power) {
    s_txPower = power;
    if (s_started) {
        return esp_wifi_set_max_tx_power(power) == ESP_OK;
    }
    return true;
}

bool WiFiClass::setAutoReconnect(bool enable) {
    s_autoReconnect = enable;
    (void)s_autoReconnect;
    return true;
}

bool WiFiClass::setScanMethod(wifi_scan_method_t method) {
    s_scanMethod = method;
    return true;
}

bool WiFiClass::setSortMethod(wifi_sort_method_t method) {
    s_sortMethod = method;
    return true;
}

int16_t WiFiClass::scanNetworks(bool async, bool showHidden, bool passive, uint32_t maxMsPerChannel) {
    (void)async;
    if (!ensureInit()) {
        return 0;
    }
    if (!s_started || (s_mode != WIFI_MODE_STA && s_mode != WIFI_MODE_APSTA)) {
        if (!mode(WIFI_MODE_STA)) {
            return 0;
        }
    }
    wifi_scan_config_t scanConfig = {};
    scanConfig.show_hidden = showHidden;
    scanConfig.scan_type = passive ? WIFI_SCAN_TYPE_PASSIVE : WIFI_SCAN_TYPE_ACTIVE;
    scanConfig.scan_time.active.min = 0;
    scanConfig.scan_time.active.max = (uint16_t)maxMsPerChannel;
    scanConfig.scan_time.passive = (uint16_t)maxMsPerChannel;
    if (esp_wifi_scan_start(&scanConfig, true) != ESP_OK) {
        s_scanCount = 0;
        return 0;
    }
    uint16_t total = 0;
    if (esp_wifi_scan_get_ap_num(&total) != ESP_OK || total == 0) {
        s_scanCount = 0;
        esp_wifi_clear_ap_list();
        return 0;
    }
    uint16_t wanted = total;
    if (wanted > (uint16_t)(sizeof(s_scanResults) / sizeof(s_scanResults[0]))) {
        wanted = (uint16_t)(sizeof(s_scanResults) / sizeof(s_scanResults[0]));
    }
    if (esp_wifi_scan_get_ap_records(&wanted, s_scanResults) != ESP_OK) {
        s_scanCount = 0;
        esp_wifi_clear_ap_list();
        return 0;
    }
    s_scanCount = wanted;
    esp_wifi_clear_ap_list();
    return (int16_t)total;
}

String WiFiClass::SSID(uint8_t networkItem) {
    if (networkItem >= s_scanCount) {
        return String();
    }
    return String(reinterpret_cast<const char *>(s_scanResults[networkItem].ssid));
}

int32_t WiFiClass::RSSI(uint8_t networkItem) {
    if (networkItem >= s_scanCount) {
        return 0;
    }
    return s_scanResults[networkItem].rssi;
}

int32_t WiFiClass::channel(uint8_t networkItem) {
    if (networkItem >= s_scanCount) {
        return 0;
    }
    return s_scanResults[networkItem].primary;
}

uint8_t *WiFiClass::BSSID(uint8_t networkItem) {
    if (networkItem >= s_scanCount) {
        return nullptr;
    }
    return s_scanResults[networkItem].bssid;
}

int32_t WiFiClass::RSSI() {
    if (!isConnected()) {
        return 0;
    }
    wifi_ap_record_t info = {};
    if (esp_wifi_sta_get_ap_info(&info) == ESP_OK) {
        return info.rssi;
    }
    return 0;
}

void WiFiClass::scanDelete() {
    s_scanCount = 0;
}

wl_status_t WiFiClass::begin(const char *ssid, const char *passphrase, int32_t channel, const uint8_t *bssid) {
    if (!ensureInit()) {
        return WL_DISCONNECTED;
    }
    if (!s_started || s_mode != WIFI_MODE_STA) {
        if (!mode(WIFI_MODE_STA)) {
            return WL_DISCONNECTED;
        }
    }
    if (ssid == nullptr) {
        return WL_CONNECT_FAILED;
    }
    wifi_config_t staConfig = {};
    strncpy(reinterpret_cast<char *>(staConfig.sta.ssid), ssid, sizeof(staConfig.sta.ssid));
    if (passphrase != nullptr) {
        strncpy(reinterpret_cast<char *>(staConfig.sta.password), passphrase, sizeof(staConfig.sta.password));
    }
    staConfig.sta.scan_method = s_scanMethod;
    staConfig.sta.sort_method = s_sortMethod;
    staConfig.sta.threshold.rssi = -127;
    staConfig.sta.pmf_cfg.capable = true;
    staConfig.sta.threshold.authmode =
        (passphrase != nullptr && strlen(passphrase) >= 8) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    if (channel > 0 && bssid != nullptr) {
        staConfig.sta.channel = (uint8_t)channel;
        memcpy(staConfig.sta.bssid, bssid, 6);
        staConfig.sta.bssid_set = 1;
    }
    xEventGroupClearBits(s_events, kBitAssoc | kBitGotIp | kBitDisconnected);
    s_status = WL_DISCONNECTED;
    const esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &staConfig);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "set STA config: %s", esp_err_to_name(err));
        s_status = WL_CONNECT_FAILED;
        return s_status;
    }
    if (s_txPower > 0) {
        esp_wifi_set_max_tx_power(s_txPower);
    }
    esp_wifi_set_ps(s_sleepEnabled ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
    const esp_err_t connectErr = esp_wifi_connect();
    if (connectErr != ESP_OK) {
        ESP_LOGE(kTag, "esp_wifi_connect: %s", esp_err_to_name(connectErr));
        s_status = WL_CONNECT_FAILED;
    }
    return s_status;
}

bool WiFiClass::disconnect(bool wifioff, bool eraseap, uint32_t timeout) {
    (void)eraseap;
    if (!s_inited) {
        return true;
    }
    if (!s_started) {
        return wifioff ? shutdownWifi() : true;
    }
    const bool wasLinked = status() == WL_CONNECTED || (xEventGroupGetBits(s_events) & kBitAssoc) != 0;
    xEventGroupClearBits(s_events, kBitDisconnected | kBitGotIp | kBitAssoc);
    s_status = WL_DISCONNECTED;
    const esp_err_t err = esp_wifi_disconnect();
    if (wasLinked && (err == ESP_OK || err == ESP_ERR_WIFI_NOT_STARTED)) {
        xEventGroupWaitBits(
            s_events,
            kBitDisconnected,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(timeout > 0 ? timeout : 2000)
        );
    }
    if (wifioff) {
        return shutdownWifi();
    }
    return true;
}

WiFiClass WiFi;
