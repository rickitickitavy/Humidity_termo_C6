//
// Created by dsporykhin on 19.04.20.
//

#include "WebServerController.h"
#include "Defines.h"
#include "Logger.h"
#include "RadioUiHandoff.h"
#include "WiFiController.h"
#include "Whtm03Sensor.h"
#include "generated/EmbeddedWebAssets.h"
#include <WiFi.h>

#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <ctype.h>
#include <string>
#include <vector>

String TEXT_PLAN = "text/plan";
String TEXT_JSON = "text/json";
String OK_RESPONSE = "OK";
String PROFILES_PARAMETER_ATTR_NAME = "parameter";

namespace {
bool httpUploadInProgress = false;

String firmwareVersionJsonField() {
    return String("\"firmwareVersion\":\"") + FIRMWARE_VERSION_STR + "\"";
}

int hexNibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

std::string urlDecode(const std::string &input) {
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        char c = input[i];
        if (c == '+') {
            out.push_back(' ');
        } else if (c == '%' && i + 2 < input.size()) {
            int hi = hexNibble(input[i + 1]);
            int lo = hexNibble(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back((char)((hi << 4) | lo));
                i += 2;
            } else {
                out.push_back(c);
            }
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string findParamInEncoded(const std::string &encoded, const char *key) {
    if (key == nullptr) {
        return "";
    }
    const std::string keyText(key);
    size_t pos = 0;
    while (pos <= encoded.size()) {
        size_t end = encoded.find('&', pos);
        if (end == std::string::npos) {
            end = encoded.size();
        }
        const std::string pair = encoded.substr(pos, end - pos);
        const size_t eq = pair.find('=');
        const std::string rawKey = eq == std::string::npos ? pair : pair.substr(0, eq);
        const std::string rawVal = eq == std::string::npos ? std::string() : pair.substr(eq + 1);
        if (urlDecode(rawKey) == keyText) {
            return urlDecode(rawVal);
        }
        if (end == encoded.size()) {
            break;
        }
        pos = end + 1;
    }
    return "";
}

class RequestParams {
public:
    explicit RequestParams(httpd_req_t *request, bool readBody) {
        char query[1024];
        if (httpd_req_get_url_query_str(request, query, sizeof(query)) == ESP_OK) {
            query_ = query;
        }
        if (readBody && request->content_len > 0) {
            body_.reserve(request->content_len);
            size_t remaining = request->content_len;
            char buffer[512];
            while (remaining > 0) {
                size_t want = remaining < sizeof(buffer) ? remaining : sizeof(buffer);
                int got = httpd_req_recv(request, buffer, want);
                if (got <= 0) {
                    break;
                }
                body_.append(buffer, (size_t)got);
                remaining -= (size_t)got;
            }
        }
    }

    String arg(const char *key) const {
        std::string value;
        if (!body_.empty()) {
            value = findParamInEncoded(body_, key);
        }
        if (value.empty() && !query_.empty()) {
            value = findParamInEncoded(query_, key);
        }
        return String(value.c_str());
    }

private:
    std::string query_;
    std::string body_;
};

const char *statusText(int code) {
    switch (code) {
    case 200:
        return "200 OK";
    case 400:
        return "400 Bad Request";
    case 404:
        return "404 Not Found";
    case 500:
        return "500 Internal Server Error";
    case 503:
        return "503 Service Unavailable";
    default:
        return "200 OK";
    }
}

esp_err_t sendText(httpd_req_t *request, int status, const String &type, const String &body) {
    httpd_resp_set_status(request, statusText(status));
    httpd_resp_set_type(request, type.c_str());
    return httpd_resp_send(request, body.c_str(), body.length());
}

esp_err_t sendCString(httpd_req_t *request, int status, const String &type, const char *body) {
    return sendText(request, status, type, String(body));
}

esp_err_t sendTemplateIndex(httpd_req_t *request) {
    const char *html = reinterpret_cast<const char *>(kEmbeddedIndexHtml);
    const size_t len = kEmbeddedIndexHtmlLen;
    String rendered;
    rendered.reserve((unsigned int)(len + 2048));
    size_t i = 0;
    while (i < len) {
        const char c = html[i];
        if (c == '%') {
            if (i + 1 < len && html[i + 1] == '%') {
                rendered += '%';
                i += 2;
                continue;
            }
            size_t j = i + 1;
            while (j < len && html[j] != '%' && (j - i) <= 64) {
                j++;
            }
            if (j < len && html[j] == '%' && j > i + 1) {
                String token;
                token.concat(html + i + 1, (unsigned int)(j - i - 1));
                rendered += WebServerController::systemSettingsProcessor(token);
                i = j + 1;
                continue;
            }
        }
        rendered += c;
        i++;
    }
    httpd_resp_set_status(request, "200 OK");
    httpd_resp_set_type(request, kEmbeddedIndexHtmlMime);
    return httpd_resp_send(request, rendered.c_str(), rendered.length());
}

esp_err_t sendEmbeddedGzip(
    httpd_req_t *request,
    const char *mime,
    const uint8_t *payload,
    size_t payloadLen
) {
    httpd_resp_set_status(request, "200 OK");
    httpd_resp_set_type(request, mime);
    if (kEmbeddedWebAssetsGzip) {
        httpd_resp_set_hdr(request, "Content-Encoding", "gzip");
    }
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, reinterpret_cast<const char *>(payload), payloadLen);
}

esp_err_t handleIndexGet(httpd_req_t *request) {
    return sendTemplateIndex(request);
}

esp_err_t handleCssGet(httpd_req_t *request) {
    return sendEmbeddedGzip(
        request,
        kEmbeddedAllCssGzMime,
        kEmbeddedAllCssGz,
        kEmbeddedAllCssGzLen
    );
}

esp_err_t handleJqueryGet(httpd_req_t *request) {
    return sendEmbeddedGzip(
        request,
        kEmbeddedJqueryJsGzMime,
        kEmbeddedJqueryJsGz,
        kEmbeddedJqueryJsGzLen
    );
}

esp_err_t handleLogGet(httpd_req_t *request) {
    httpd_resp_set_status(request, "200 OK");
    httpd_resp_set_type(request, "text/html");
    return httpd_resp_sendstr(request, &LOGGER.logData[0]);
}

esp_err_t handleStatusApi(httpd_req_t *request) {
    String json = "{";
    json += firmwareVersionJsonField();
    json += ",\"available\":";
    json += whtm03Sensor.available() ? "true" : "false";
    json += ",\"hasReading\":";
    json += whtm03Sensor.hasValidReading() ? "true" : "false";
    json += ",\"mqttConnected\":";
    json += radioUiMqttConnected() ? "true" : "false";
    json += ",\"temperatureSource\":\"";
    json += whtm03Sensor.ds18b20Present() ? "ds18b20" : "analog";
    json += "\"";
    if (whtm03Sensor.hasValidReading()) {
        json += ",\"temperatureC\":";
        json += String(whtm03Sensor.temperatureC(), 2);
        json += ",\"humidityPct\":";
        json += String(whtm03Sensor.humidityPct(), 2);
    } else {
        json += ",\"temperatureC\":null,\"humidityPct\":null";
    }
    json += "}";
    return sendText(request, 200, TEXT_JSON, json);
}

esp_err_t handleRadioApi(httpd_req_t *request) {
    RequestParams params(request, true);
    const String action = params.arg("action");
    if (action.isEmpty()) {
        return sendCString(request, 400, TEXT_JSON, "{\"ok\":false,\"error\":\"missing_action\"}");
    }

    RadioUiRequestStatus status = RadioUiRequestStatus::Busy;
    if (action == "switchZigbee") {
        status = radioUiRequestSwitchToZigbee();
    } else if (action == "pair") {
        status = radioUiRequestPairZigbee();
    } else {
        return sendCString(request, 400, TEXT_JSON, "{\"ok\":false,\"error\":\"unknown_action\"}");
    }

    if (status == RadioUiRequestStatus::Accepted) {
        return sendCString(request, 200, TEXT_JSON, "{\"ok\":true}");
    }
    if (status == RadioUiRequestStatus::AlreadyZigbee) {
        return sendCString(request, 200, TEXT_JSON, "{\"ok\":false,\"error\":\"already_zigbee\"}");
    }
    return sendCString(request, 200, TEXT_JSON, "{\"ok\":false,\"error\":\"busy\"}");
}

esp_err_t handleSettingsApi(httpd_req_t *request) {
    LOGGER.info("apiSettings");

    const String parameterAttrName = "parameter";
    RequestParams params(request, request->method == HTTP_POST);

    String operation = params.arg(PROFILES_OPERATION_ATTR_NAME);
    String parameter = params.arg(parameterAttrName.c_str());

    if (parameter.isEmpty()) {
        const String message = "\"" + parameterAttrName + "\" can't be null";
        return sendText(request, 200, TEXT_PLAN, message);
    }

    if (parameter == "wifi") {
        LOGGER.info("all setting.");

        String wifiSSID = params.arg("network>ssid");
        String wifiPassword = params.arg("network>password");
        String wifiHostName = params.arg("network>hostName");

        LOGGER.info("   start check");
        if (wifiSSID.isEmpty()) {
            return sendCString(request, 503, TEXT_PLAN, "wiFiSsId can't be null");
        }
        if (wifiPassword.isEmpty()) {
            return sendCString(request, 503, TEXT_PLAN, "wiFiPassword can't be null");
        }
        LOGGER.info("   saving...");
        NetworkSettings networkSettings;
        wifiSSID.toCharArray(&networkSettings.ssid[0], sizeof(networkSettings.ssid));
        wifiPassword.toCharArray(&networkSettings.password[0], sizeof(networkSettings.password));
        wifiHostName.toCharArray(&networkSettings.hostName[0], sizeof(networkSettings.hostName));
        sendCString(request, 200, TEXT_PLAN, OK_RESPONSE.c_str());
        WebServerController::settingsManager->getNavigator()->saveNetworkSettingsAndRestart(&networkSettings);
        LOGGER.info("   saved");
        return ESP_OK;
    }

    if (operation == PARAMETER_OPERATION_READ) {
        const String message = WebServerController::settingsManager->getNavigator()->getSettingByName(parameter);
        return sendText(request, 200, TEXT_PLAN, message);
    }

    // Write one or several pipe-separated parameters.
    int paramsCount = 1;
    for (size_t i = 0; i < parameter.length(); ++i) {
        if (parameter.charAt((unsigned int)i) == '|') {
            paramsCount++;
        }
    }
    std::vector<String> paramList((size_t)paramsCount);
    size_t cursor = 0;
    int paramIndex = 0;
    for (int i = 0; i < paramsCount; ++i) {
        int separator = parameter.indexOf('|', (unsigned int)cursor);
        if (separator < 0) {
            paramList[(size_t)paramIndex++] = parameter.substring((unsigned int)cursor);
        } else {
            paramList[(size_t)paramIndex++] = parameter.substring((unsigned int)cursor, (unsigned int)separator);
            cursor = (size_t)separator + 1;
        }
    }
    for (int i = 0; i < paramsCount; ++i) {
        LOGGER.debug(paramList[(size_t)i]);
    }

    const String message = WebServerController::settingsManager->getNavigator()->saveSettingsByNames(
        paramList.data(),
        paramsCount
    );
    if (message.isEmpty()) {
        return sendCString(request, 200, TEXT_PLAN, OK_RESPONSE.c_str());
    }
    LOGGER.error(message);
    return sendText(request, 503, TEXT_PLAN, message);
}

bool extractBoundary(httpd_req_t *request, std::string &boundary) {
    const size_t typeLen = httpd_req_get_hdr_value_len(request, "Content-Type");
    if (typeLen == 0) {
        return false;
    }
    std::vector<char> header(typeLen + 1, '\0');
    if (httpd_req_get_hdr_value_str(request, "Content-Type", header.data(), header.size()) != ESP_OK) {
        return false;
    }
    std::string headerText(header.data());
    const size_t pos = headerText.find("boundary=");
    if (pos == std::string::npos) {
        return false;
    }
    size_t start = pos + 9;
    if (start < headerText.size() && headerText[start] == '"') {
        start++;
    }
    size_t end = start;
    while (end < headerText.size() && headerText[end] != '"' && headerText[end] != ';'
           && headerText[end] != ' ') {
        end++;
    }
    if (end <= start) {
        return false;
    }
    boundary = headerText.substr(start, end - start);
    return true;
}

int recvBodyChunk(httpd_req_t *request, char *buffer, size_t want) {
    for (int attempt = 0; attempt < 5; ++attempt) {
        const int got = httpd_req_recv(request, buffer, want);
        if (got == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        return got;
    }
    return HTTPD_SOCK_ERR_TIMEOUT;
}

esp_err_t handleFirmwareUpload(httpd_req_t *request) {
    if (WebServerController::isHttpUploadInProgress()) {
        LOGGER.error("HTTP OTA rejected: upload already in progress");
        return sendCString(request, 500, TEXT_PLAN, "Upload failed");
    }
    if (!WebServerController::settingsManager) {
        return sendCString(request, 500, TEXT_PLAN, "Upload failed");
    }
    {
        const wifi_mode_t mode = WiFi.getMode();
        if (!(mode == WIFI_AP || mode == WIFI_AP_STA || WiFi.isConnected())) {
            LOGGER.error("HTTP OTA rejected: not allowed in current WiFi mode");
            return sendCString(request, 500, TEXT_PLAN, "Upload failed");
        }
    }

    std::string boundary;
    if (!extractBoundary(request, boundary)) {
        return sendCString(request, 400, TEXT_PLAN, "Upload failed");
    }
    if (request->content_len == 0) {
        return sendCString(request, 400, TEXT_PLAN, "Upload failed");
    }

    // Parse multipart header first: wait for \r\n\r\n after the part headers.
    std::string headerBuf;
    std::string pending;
    size_t remaining = request->content_len;
    char chunk[1024];
    bool headerDone = false;
    while (remaining > 0 && !headerDone) {
        const size_t want = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
        const int got = recvBodyChunk(request, chunk, want);
        if (got <= 0) {
            LOGGER.error("HTTP OTA recv failed");
            return sendCString(request, 500, TEXT_PLAN, "Upload failed");
        }
        remaining -= (size_t)got;
        headerBuf.append(chunk, (size_t)got);
        const size_t headerEnd = headerBuf.find("\r\n\r\n");
        if (headerEnd != std::string::npos) {
            pending = headerBuf.substr(headerEnd + 4);
            headerBuf.resize(headerEnd);
            headerDone = true;
        } else if (headerBuf.size() > 8192) {
            LOGGER.error("HTTP OTA multipart header too large");
            return sendCString(request, 400, TEXT_PLAN, "Upload failed");
        }
    }
    if (!headerDone) {
        return sendCString(request, 400, TEXT_PLAN, "Upload failed");
    }

    LOGGER.info("HTTP OTA start (firmware)");
    httpUploadInProgress = true;

    const esp_partition_t *updatePartition = esp_ota_get_next_update_partition(nullptr);
    if (updatePartition == nullptr) {
        LOGGER.error("HTTP OTA: no update partition");
        httpUploadInProgress = false;
        return sendCString(request, 500, TEXT_PLAN, "Upload failed");
    }
    esp_ota_handle_t otaHandle = 0;
    esp_err_t otaErr = esp_ota_begin(updatePartition, OTA_SIZE_UNKNOWN, &otaHandle);
    if (otaErr != ESP_OK) {
        LOGGER.error("HTTP OTA begin failed: " + String((int)otaErr));
        httpUploadInProgress = false;
        return sendCString(request, 500, TEXT_PLAN, "Upload failed");
    }

    std::vector<uint8_t> otaBuffer;
    otaBuffer.reserve(8192);
    bool otaFailed = false;
    const std::string marker = "\r\n--" + boundary + "--";

    auto flushChunk = [&](const uint8_t *data, size_t len) -> bool {
        if (len == 0) {
            return true;
        }
        otaBuffer.insert(otaBuffer.end(), data, data + len);
        while (otaBuffer.size() >= 4096) {
            const esp_err_t err = esp_ota_write(otaHandle, otaBuffer.data(), 4096);
            if (err != ESP_OK) {
                LOGGER.error("HTTP OTA write failed: " + String((int)err));
                otaFailed = true;
                return false;
            }
            otaBuffer.erase(otaBuffer.begin(), otaBuffer.begin() + 4096);
        }
        return true;
    };

    bool bodyDone = false;
    auto processPending = [&](bool finalChunk) -> bool {
        const size_t markerPos = pending.find(marker);
        if (markerPos != std::string::npos) {
            if (markerPos > 0) {
                if (!flushChunk(reinterpret_cast<const uint8_t *>(pending.data()), markerPos)) {
                    return false;
                }
            }
            pending.clear();
            bodyDone = true;
            return true;
        }
        if (finalChunk) {
            if (!pending.empty()) {
                if (!flushChunk(reinterpret_cast<const uint8_t *>(pending.data()), pending.size())) {
                    return false;
                }
            }
            pending.clear();
            return true;
        }
        const size_t keep = marker.size() > 1 ? marker.size() - 1 : 0;
        if (pending.size() > keep) {
            const size_t emit = pending.size() - keep;
            if (!flushChunk(reinterpret_cast<const uint8_t *>(pending.data()), emit)) {
                return false;
            }
            pending.erase(0, emit);
        }
        return true;
    };

    if (!processPending(false)) {
        otaFailed = true;
    }
    while (!bodyDone && !otaFailed && remaining > 0) {
        const size_t want = remaining < sizeof(chunk) ? remaining : sizeof(chunk);
        const int got = recvBodyChunk(request, chunk, want);
        if (got <= 0) {
            LOGGER.error("HTTP OTA body recv failed");
            otaFailed = true;
            break;
        }
        remaining -= (size_t)got;
        pending.append(chunk, (size_t)got);
        if (!processPending(false)) {
            otaFailed = true;
        }
    }
    if (!otaFailed && !bodyDone) {
        if (!processPending(true)) {
            otaFailed = true;
        }
    }

    if (!otaFailed && !otaBuffer.empty()) {
        const esp_err_t err = esp_ota_write(otaHandle, otaBuffer.data(), otaBuffer.size());
        if (err != ESP_OK) {
            LOGGER.error("HTTP OTA final write failed: " + String((int)err));
            otaFailed = true;
        }
        otaBuffer.clear();
    }

    if (!otaFailed) {
        otaErr = esp_ota_end(otaHandle);
        if (otaErr != ESP_OK) {
            LOGGER.error("HTTP OTA end failed: " + String((int)otaErr));
            otaFailed = true;
        } else {
            otaErr = esp_ota_set_boot_partition(updatePartition);
            if (otaErr != ESP_OK) {
                LOGGER.error("HTTP OTA set boot partition failed: " + String((int)otaErr));
                otaFailed = true;
            }
        }
    } else {
        esp_ota_abort(otaHandle);
    }

    if (otaFailed) {
        httpUploadInProgress = false;
        return sendCString(request, 500, TEXT_PLAN, "Upload failed");
    }

    sendCString(request, 200, TEXT_PLAN, OK_RESPONSE.c_str());
    delay(500);
    // Clean RF down before restart so C6 warm boot can rejoin STA.
    WiFi.disconnect(false, false, 2000);
    delay(200);
    WiFi.mode(WIFI_OFF);
    delay(400);
    ESP.restart();
    return ESP_OK;
}

esp_err_t handleNotFound(httpd_req_t *request, httpd_err_code_t /*error*/) {
    LOGGER.error("url not found: \"" + String(request->uri) + "\"");
    return sendCString(request, 404, TEXT_PLAN, "not found");
}

httpd_handle_t s_server = nullptr;
}  // namespace

SettingsManager *WebServerController::settingsManager = nullptr;

WebServerController::WebServerController(SettingsManager *settingsManager) {
    WebServerController::settingsManager = settingsManager;

    if (s_server != nullptr) {
        LOGGER.info(" Web server already running");
        return;
    }
    LOGGER.info(" Starting web server...");
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_uri_handlers = 16;
    config.max_open_sockets = 12;
    config.lru_purge_enable = true;
    config.stack_size = 12288;
    if (httpd_start(&s_server, &config) != ESP_OK) {
        LOGGER.error("Failed to start HTTP server");
        s_server = nullptr;
        return;
    }

    static const httpd_uri_t routes[] = {
        {"/", HTTP_GET, handleIndexGet, nullptr},
        {"/index.html", HTTP_GET, handleIndexGet, nullptr},
        {"/css/all.css", HTTP_GET, handleCssGet, nullptr},
        {"/js/jq/jquery-3.4.1.js", HTTP_GET, handleJqueryGet, nullptr},
        {"/log", HTTP_GET, handleLogGet, nullptr},
        {"/settingsApi", HTTP_GET, handleSettingsApi, nullptr},
        {"/settingsApi", HTTP_POST, handleSettingsApi, nullptr},
        {"/statusApi", HTTP_GET, handleStatusApi, nullptr},
        {"/radioApi", HTTP_POST, handleRadioApi, nullptr},
        {"/update/code", HTTP_POST, handleFirmwareUpload, nullptr},
    };
    for (const httpd_uri_t &route : routes) {
        httpd_register_uri_handler(s_server, &route);
    }
    httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, handleNotFound);
}

void WebServerController::rebind() {
    if (s_server == nullptr) {
        return;
    }
    // ESP-IDF's httpd listens on all interfaces; no socket rebind is required
    // after a STA reconnect.
    LOGGER.info("HTTP server stays bound after Wi-Fi reconnect");
}

bool WebServerController::isHttpUploadInProgress() {
    return httpUploadInProgress;
}

bool WebServerController::isOtaAllowed() {
    const wifi_mode_t mode = WiFi.getMode();
    if (mode == WIFI_AP || mode == WIFI_AP_STA) {
        return true;
    }
    return WiFi.isConnected();
}

String WebServerController::systemSettingsProcessor(const String &paramName) {
    if (paramName == "network>staMac") {
        return WiFiController::staMacAddress();
    }
    if (paramName == "firmwareVersion") {
        return String(FIRMWARE_VERSION_STR);
    }
    if (settingsManager == nullptr || settingsManager->getNavigator() == nullptr) {
        return String();
    }
    return settingsManager->getNavigator()->getSettingByName(paramName);
}
