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
#include <Update.h>
#include <WiFi.h>

namespace {
String firmwareVersionJsonField() {
    return String("\"firmwareVersion\":\"") + FIRMWARE_VERSION_STR + "\"";
}
}  // namespace

String TEXT_PLAN = "text/plan";
String TEXT_JSON = "text/json";
String OK_RESPONSE = "OK";
String PROFILES_PARAMETER_ATTR_NAME = "parameter";

SettingsManager *WebServerController::settingsManager;
bool WebServerController::httpUploadInProgress = false;

namespace {

void sendEmbeddedGzip(
    AsyncWebServerRequest *request,
    const char *mime,
    const uint8_t *payload,
    size_t payloadLen
) {
    AsyncWebServerResponse *response = request->beginResponse(200, mime, payload, payloadLen);
    if (kEmbeddedWebAssetsGzip) {
        response->addHeader("Content-Encoding", "gzip");
    }
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}

}  // namespace

WebServerController::WebServerController(SettingsManager *settingsManager) {
    WebServerController::settingsManager = settingsManager;

    LOGGER.info(" Starting web server...");

    webServer = new AsyncWebServer(80);

    webServer->on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send(
            200,
            kEmbeddedIndexHtmlMime,
            reinterpret_cast<const char *>(kEmbeddedIndexHtml),
            systemSettingsProcessor
        );
    });

    webServer->on("/index.html", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send(
            200,
            kEmbeddedIndexHtmlMime,
            reinterpret_cast<const char *>(kEmbeddedIndexHtml),
            systemSettingsProcessor
        );
    });

    webServer->on("/css/all.css", HTTP_GET, [](AsyncWebServerRequest *request) {
        sendEmbeddedGzip(
            request,
            kEmbeddedAllCssGzMime,
            kEmbeddedAllCssGz,
            kEmbeddedAllCssGzLen
        );
    });

    webServer->on("/js/jq/jquery-3.4.1.js", HTTP_GET, [](AsyncWebServerRequest *request) {
        sendEmbeddedGzip(
            request,
            kEmbeddedJqueryJsGzMime,
            kEmbeddedJqueryJsGz,
            kEmbeddedJqueryJsGzLen
        );
    });

    webServer->on("/log", HTTP_GET, [](AsyncWebServerRequest *request) {
        request->send(200, "text/html", &LOGGER.logData[0]);
    });

    webServer->on("/settingsApi", HTTP_GET, settingsApiProcessor);
    webServer->on("/settingsApi", HTTP_POST, settingsApiProcessor);
    webServer->on("/statusApi", HTTP_GET, statusApiProcessor);
    webServer->on("/radioApi", HTTP_POST, radioApiProcessor);

    webServer->on(
        "/update/code",
        HTTP_POST,
        updateCodePostProcessor,
        [](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len,
           bool final) { updateUploadHandler(request, filename, index, data, len, final); }
    );

    webServer->onNotFound(loadFileByUrl);

    webServer->begin();
}

void WebServerController::rebind() {
    if (webServer == nullptr) {
        return;
    }
    LOGGER.info("Rebinding AsyncWebServer after Wi-Fi reconnect");
    webServer->end();
    delay(50);
    webServer->begin();
}

bool WebServerController::isHttpUploadInProgress() {
    return httpUploadInProgress;
}

void WebServerController::statusApiProcessor(AsyncWebServerRequest *request) {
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
    request->send(200, TEXT_JSON, json);
}

void WebServerController::radioApiProcessor(AsyncWebServerRequest *request) {
    const String action = request->arg("action");
    if (action.isEmpty()) {
        request->send(400, TEXT_JSON, "{\"ok\":false,\"error\":\"missing_action\"}");
        return;
    }

    RadioUiRequestStatus status = RadioUiRequestStatus::Busy;
    if (action == "switchZigbee") {
        status = radioUiRequestSwitchToZigbee();
    } else if (action == "pair") {
        status = radioUiRequestPairZigbee();
    } else {
        request->send(400, TEXT_JSON, "{\"ok\":false,\"error\":\"unknown_action\"}");
        return;
    }

    if (status == RadioUiRequestStatus::Accepted) {
        request->send(200, TEXT_JSON, "{\"ok\":true}");
        return;
    }
    if (status == RadioUiRequestStatus::AlreadyZigbee) {
        request->send(200, TEXT_JSON, "{\"ok\":false,\"error\":\"already_zigbee\"}");
        return;
    }
    request->send(200, TEXT_JSON, "{\"ok\":false,\"error\":\"busy\"}");
}

bool WebServerController::isOtaAllowed() {
    const wifi_mode_t mode = WiFi.getMode();
    if (mode == WIFI_AP || mode == WIFI_AP_STA) {
        return true;
    }
    return WiFi.isConnected();
}

void WebServerController::updateUploadHandler(
    AsyncWebServerRequest *request,
    const String &filename,
    size_t index,
    uint8_t *data,
    size_t len,
    bool final
) {
    (void) filename;

    if (index == 0) {
        if (httpUploadInProgress) {
            LOGGER.error("HTTP OTA rejected: upload already in progress");
            return;
        }
        if (!isOtaAllowed()) {
            LOGGER.error("HTTP OTA rejected: not allowed in current WiFi mode");
            return;
        }
        httpUploadInProgress = true;
        LOGGER.info("HTTP OTA start (firmware)");
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
            Update.printError(Serial);
            httpUploadInProgress = false;
            return;
        }
    }

    if (len > 0) {
        if (Update.write(data, len) != len) {
            Update.printError(Serial);
        }
    }

    if (final) {
        if (!Update.end(true)) {
            Update.printError(Serial);
            httpUploadInProgress = false;
        }
    }
}

void WebServerController::updateCodePostProcessor(AsyncWebServerRequest *request) {
    if (Update.hasError() || !httpUploadInProgress) {
        const String message = Update.hasError() ? Update.errorString() : "Upload failed";
        request->send(500, TEXT_PLAN, message);
        Update.abort();
        httpUploadInProgress = false;
        return;
    }
    request->send(200, TEXT_PLAN, OK_RESPONSE);
    delay(500);
    // Clean RF down before restart so C6 warm boot can rejoin STA.
    WiFi.disconnect(false, false, 2000);
    delay(200);
    WiFi.mode(WIFI_OFF);
    delay(400);
    ESP.restart();
}

/**
 * Change system settings handler
 * @param request
 */
void WebServerController::settingsApiProcessor(AsyncWebServerRequest *request) {

    LOGGER.info("apiSettings");

    String parameterAttrName = "parameter";
    String valueAttrName = "value";

    String operation = request->arg(PROFILES_OPERATION_ATTR_NAME);
    String parameter = request->arg(parameterAttrName);

    if (!parameter || parameter.isEmpty()) {
        String message = "\"" + parameterAttrName + "\" can't be null";
        request->send(200, TEXT_PLAN, message);
    } else if (parameter == "wifi") {
        if (operation = PARAMETER_OPERATION_WRITE) {
            LOGGER.info("all setting.");

            String wifiSSID = request->arg("network>ssid");
            String wifiPassword = request->arg("network>password");
            String wifiHostName = request->arg("network>hostName");
            String mqttServer = request->arg("mqtt>server");
            String mqttPort = request->arg("mqtt>port");
            String mqttDeviceName = request->arg("mqtt>deviceName");
            String mqttReconnectIntervalMs = request->arg("mqtt>reconnectIntervalMs");

            LOGGER.info("   start check");

            if (!wifiSSID || wifiSSID.isEmpty()) {
                request->send(503, TEXT_PLAN, "wiFiSsId can't be null");
            } else if (!wifiPassword || wifiPassword.isEmpty()) {
                request->send(503, TEXT_PLAN, "wiFiPassword can't be null");
            } else {
                LOGGER.info("   saving...");

                NetworkSettings networkSettings;
                wifiSSID.toCharArray(&networkSettings.ssid[0], sizeof(networkSettings.ssid));
                wifiPassword.toCharArray(&networkSettings.password[0],
                                         sizeof(networkSettings.password));
                wifiHostName.toCharArray(&networkSettings.hostName[0],
                                         sizeof(networkSettings.hostName));
                request->send(200, TEXT_PLAN, OK_RESPONSE);

                settingsManager->getNavigator()->saveNetworkSettingsAndRestart(&networkSettings);
                LOGGER.info("   saved");
            }
        } else {
            String message = "Read operation for \"wifi\" block unsupported. Use read for every parameter";
            LOGGER.error(message);
            request->send(200, TEXT_PLAN, message);
        }
    } else {
        if (operation == PARAMETER_OPERATION_READ) {
            String message = settingsManager->getNavigator()->getSettingByName(parameter);
            request->send(200, TEXT_PLAN, message);
        } else {
            // Запись параметров

            //  Подсчет кол-ва параметров
            int paramsCount = 1;
            int indexOfParamSeparator = -1;
            while ((indexOfParamSeparator = parameter.indexOf('|', indexOfParamSeparator + 1)) >= 0)
                paramsCount++;

            String params[paramsCount];

            // Соберем массивы
            indexOfParamSeparator = parameter.indexOf('|');
            int startCopyIndex = 0;
            int paramIndex = 0;
            if (parameter.indexOf('|') >= 0)
                do {
                    params[paramIndex++] = indexOfParamSeparator == -1
                                           ? parameter.substring(startCopyIndex)
                                           : parameter.substring(startCopyIndex, indexOfParamSeparator);
                    startCopyIndex = indexOfParamSeparator + 1;
                } while ((indexOfParamSeparator = parameter.indexOf('|', indexOfParamSeparator + 1)) >= 0);
            // последний элемент
            if (startCopyIndex < parameter.length()) {
                params[paramIndex] = indexOfParamSeparator == -1
                                     ? parameter.substring(startCopyIndex)
                                     : parameter.substring(startCopyIndex, indexOfParamSeparator);
            }

            for (int i = 0; i < paramsCount; LOGGER.debug(params[i++]));

            String message = settingsManager->getNavigator()->saveSettingsByNames(&params[0], paramsCount);

            if (message.isEmpty()) {
                request->send(200, TEXT_PLAN, OK_RESPONSE);
            } else {
                request->send(503, TEXT_PLAN, message);
                LOGGER.error(message);
            }

        }
    }

}
//----------------------------------------------------------------------


void WebServerController::loadFileByUrl(AsyncWebServerRequest *request) {
    LOGGER.error("url not found: \"" + request->url() + "\"");
    request->send(404, TEXT_PLAN, "not found");
}
//----------------------------------------------------------------------


String WebServerController::systemSettingsProcessor(const String &paramName) {
    if (paramName == "network>staMac") {
        return WiFiController::staMacAddress();
    }
    if (paramName == "firmwareVersion") {
        return String(FIRMWARE_VERSION_STR);
    }
    return settingsManager->getNavigator()->getSettingByName(paramName);
}
//----------------------------------------------------------------------
