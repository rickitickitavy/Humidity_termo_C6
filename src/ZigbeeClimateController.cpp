#include "ZigbeeClimateController.h"
#include "DeviceIdentity.h"
#include "Logger.h"
#include "RadioMode.h"
#include "StatusLed.h"
#include "Whtm03Sensor.h"
#include "pins.h"

#ifndef ZIGBEE_MODE_ZCZR
#error "Zigbee ZCZR mode is required (-DZIGBEE_MODE_ZCZR)"
#endif

#include <Preferences.h>
#include <cmath>

#include "Zigbee.h"
#include "esp_zigbee_cluster.h"
#include "esp_zigbee_core.h"
#include "nwk/esp_zigbee_nwk.h"
#include "zdo/esp_zigbee_zdo_command.h"
#include "zcl/esp_zigbee_zcl_command.h"

namespace {
constexpr uint8_t kClimateEndpoint = 1;
constexpr uint8_t kCoordinatorEndpoint = 1;
constexpr uint16_t kSwitchToWifiClusterId = 0xFC00;
constexpr uint8_t kSwitchToWifiCommandId = 0x01;
constexpr uint8_t kEndpointDescriptorRevision = 6;
constexpr char kZigbeePrefsNamespace[] = "zb_join";
constexpr char kZigbeeJoinedKey[] = "joined";
constexpr char kZigbeeEpRevKey[] = "ep_rev";

class ClimateZigbeeEp : public ZigbeeTempSensor {
public:
    explicit ClimateZigbeeEp(uint8_t endpoint) : ZigbeeTempSensor(endpoint) {}

    void presentAsClimateSensor() {
        _device_id = ESP_ZB_HA_TEMPERATURE_SENSOR_DEVICE_ID;
        _ep_config.app_device_id = ESP_ZB_HA_TEMPERATURE_SENSOR_DEVICE_ID;
    }

    bool humidityClusterPresent() const {
        return _cluster_list != nullptr
            && esp_zb_cluster_list_get_cluster(
                   _cluster_list,
                   ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
                   ESP_ZB_ZCL_CLUSTER_SERVER_ROLE)
                != nullptr;
    }

    bool addSwitchToWifiCluster() {
        if (_cluster_list == nullptr) {
            return false;
        }
        esp_zb_attribute_list_t *customCluster =
            esp_zb_zcl_attr_list_create(kSwitchToWifiClusterId);
        if (customCluster == nullptr) {
            return false;
        }
        const esp_err_t ret = esp_zb_cluster_list_add_custom_cluster(
            _cluster_list,
            customCluster,
            ESP_ZB_ZCL_CLUSTER_SERVER_ROLE
        );
        if (ret != ESP_OK) {
            LOGGER.error(String("Failed to add custom cluster 0xFC00: ") + String((int)ret));
            return false;
        }
        return true;
    }

    // Prefer binding-table destination after local bind; fall back to coordinator short addr.
    bool reportAttrToCoordinator(uint16_t clusterId, uint16_t attrId, bool useBindingTable) {
        esp_zb_zcl_report_attr_cmd_t reportCmd;
        memset(&reportCmd, 0, sizeof(reportCmd));
        if (useBindingTable) {
            reportCmd.address_mode = ESP_ZB_APS_ADDR_MODE_DST_ADDR_ENDP_NOT_PRESENT;
        } else {
            reportCmd.address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT;
            reportCmd.zcl_basic_cmd.dst_addr_u.addr_short = 0x0000;
            reportCmd.zcl_basic_cmd.dst_endpoint = kCoordinatorEndpoint;
        }
        reportCmd.zcl_basic_cmd.src_endpoint = _endpoint;
        reportCmd.clusterID = clusterId;
        reportCmd.attributeID = attrId;
        reportCmd.manuf_specific = 0x00U;
        reportCmd.direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_CLI;
        reportCmd.dis_default_resp = 0x00U;
        return reportClusterAttribute(&reportCmd);
    }
};

ClimateZigbeeEp climateEp(kClimateEndpoint);
ZigbeeClimateController::SwitchToWifiCallback gSwitchToWifiCallback = nullptr;
bool gJoinedPersisted = false;
bool gHumidityClusterReady = false;
bool gTemperatureBoundOk = false;
bool gHumidityBoundOk = false;
unsigned long gLastBindAttemptMs = 0;
bool gEndpointConfigured = false;
bool gEndpointRegistered = false;

uint8_t loadEpRevision() {
    Preferences preferences;
    if (!preferences.begin(kZigbeePrefsNamespace, true)) {
        return 0;
    }
    const uint8_t revision = preferences.getUChar(kZigbeeEpRevKey, 0);
    preferences.end();
    return revision;
}

void storeEpRevision(uint8_t revision) {
    Preferences preferences;
    if (!preferences.begin(kZigbeePrefsNamespace, false)) {
        return;
    }
    preferences.putUChar(kZigbeeEpRevKey, revision);
    preferences.end();
}

bool loadJoinedFlag() {
    Preferences preferences;
    if (!preferences.begin(kZigbeePrefsNamespace, true)) {
        return false;
    }
    const bool joined = preferences.getBool(kZigbeeJoinedKey, false);
    preferences.end();
    return joined;
}

void storeJoinedFlag(bool joined) {
    Preferences preferences;
    if (!preferences.begin(kZigbeePrefsNamespace, false)) {
        return;
    }
    preferences.putBool(kZigbeeJoinedKey, joined);
    preferences.end();
    gJoinedPersisted = joined;
}

void onBindResult(esp_zb_zdp_status_t zdoStatus, void *userCtx) {
    const uint16_t clusterId = static_cast<uint16_t>(reinterpret_cast<uintptr_t>(userCtx));
    if (zdoStatus != ESP_ZB_ZDP_STATUS_SUCCESS) {
        LOGGER.error(
            "Zigbee bind cluster 0x" + String(clusterId, HEX) + " status=0x" + String((int)zdoStatus, HEX)
        );
        return;
    }
    LOGGER.info("Zigbee bind cluster 0x" + String(clusterId, HEX) + " → coordinator OK");
    if (clusterId == ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT) {
        gTemperatureBoundOk = true;
    } else if (clusterId == ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT) {
        gHumidityBoundOk = true;
    }
}

// Local binding table: our T/RH server clusters → coordinator IEEE
// (Espressif: ADDR_MODE_NONE reports require APS bind; see esp-zigbee-sdk #344).
void bindClusterToCoordinator(uint16_t clusterId) {
    if (!esp_zb_lock_acquire(pdMS_TO_TICKS(1000))) {
        LOGGER.error("Zigbee lock failed for bind");
        return;
    }
    esp_zb_ieee_addr_t coordinatorIeee;
    memset(coordinatorIeee, 0, sizeof(coordinatorIeee));
    if (esp_zb_ieee_address_by_short(0x0000, coordinatorIeee) != ESP_OK) {
        esp_zb_lock_release();
        LOGGER.error("Failed to resolve coordinator IEEE for bind");
        return;
    }
    esp_zb_zdo_bind_req_param_t bindReq;
    memset(&bindReq, 0, sizeof(bindReq));
    // Binding entry is stored on this device — Bind_req is addressed to ourselves.
    esp_zb_get_long_address(bindReq.src_address);
    bindReq.src_endp = kClimateEndpoint;
    bindReq.cluster_id = clusterId;
    bindReq.dst_addr_mode = ESP_ZB_ZDO_BIND_DST_ADDR_MODE_64_BIT_EXTENDED;
    memcpy(bindReq.dst_address_u.addr_long, coordinatorIeee, sizeof(esp_zb_ieee_addr_t));
    bindReq.dst_endp = kCoordinatorEndpoint;
    bindReq.req_dst_addr = esp_zb_get_short_address();
    esp_zb_zdo_device_bind_req(
        &bindReq,
        onBindResult,
        reinterpret_cast<void *>(static_cast<uintptr_t>(clusterId))
    );
    esp_zb_lock_release();
    LOGGER.info("Requested bind cluster 0x" + String(clusterId, HEX) + " → coordinator");
}

void ensureCoordinatorBinds(unsigned long nowMs) {
    if (!Zigbee.connected()) {
        return;
    }
    if (gTemperatureBoundOk && gHumidityBoundOk) {
        return;
    }
    if ((gLastBindAttemptMs != 0) && ((nowMs - gLastBindAttemptMs) < 5000UL)) {
        return;
    }
    gLastBindAttemptMs = nowMs;
    if (!gTemperatureBoundOk) {
        bindClusterToCoordinator(ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT);
    }
    if (!gHumidityBoundOk) {
        bindClusterToCoordinator(ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT);
    }
}

void onCustomClusterCommand(const esp_zb_zcl_custom_cluster_command_message_t *message) {
    if (message == nullptr) {
        return;
    }
    if (message->info.cluster != kSwitchToWifiClusterId) {
        return;
    }
    if (message->info.command.id != kSwitchToWifiCommandId) {
        return;
    }
    LOGGER.info("ZCL switch-to-WiFi command received");
    statusLed.pulseActivity();
    if (gSwitchToWifiCallback != nullptr) {
        gSwitchToWifiCallback();
    }
}
}  // namespace

ZigbeeClimateController zigbeeClimateController;

// The manual report-attribute command requires a matching ZCL reporting-info
// entry, but having that entry active lets the stack's automatic reporting
// engine send change/periodic reports in addition to our explicit 2 s reports
// (doubling on-air packets). Create/refresh the entries, then stop the automatic
// scheduler: the stopped entry stays in the table so manual reports work.
void disableAutoReporting() {
    if (!esp_zb_lock_acquire(pdMS_TO_TICKS(1000))) {
        LOGGER.error("Zigbee lock failed while stopping auto-reporting");
        return;
    }
    esp_zb_zcl_attr_location_info_t tempLocation = {};
    tempLocation.endpoint_id = kClimateEndpoint;
    tempLocation.cluster_id = ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT;
    tempLocation.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
    tempLocation.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    tempLocation.attr_id = ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID;
    const esp_err_t tempErr = esp_zb_zcl_stop_attr_reporting(tempLocation);

    esp_zb_zcl_attr_location_info_t humidityLocation = {};
    humidityLocation.endpoint_id = kClimateEndpoint;
    humidityLocation.cluster_id = ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT;
    humidityLocation.cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE;
    humidityLocation.manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC;
    humidityLocation.attr_id = ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID;
    const esp_err_t humidityErr = esp_zb_zcl_stop_attr_reporting(humidityLocation);
    esp_zb_lock_release();

    if (tempErr != ESP_OK || humidityErr != ESP_OK) {
        LOGGER.error(
            "Failed to disable Zigbee auto-reporting: T=" + String((int)tempErr)
            + " RH=" + String((int)humidityErr)
        );
    }
}

bool ZigbeeClimateController::begin(SwitchToWifiCallback onSwitchToWifi) {
    if (started) {
        switchToWifiCallback = onSwitchToWifi;
        gSwitchToWifiCallback = onSwitchToWifi;
        return true;
    }
    switchToWifiCallback = onSwitchToWifi;
    gSwitchToWifiCallback = onSwitchToWifi;
    gHumidityClusterReady = false;
    gTemperatureBoundOk = false;
    gHumidityBoundOk = false;
    gLastBindAttemptMs = 0;
    gJoinedPersisted = loadJoinedFlag();

    const uint8_t storedEpRevision = loadEpRevision();
    const bool endpointDescriptorChanged = storedEpRevision != kEndpointDescriptorRevision;
    const bool eraseZigbeeNvs = !gJoinedPersisted || endpointDescriptorChanged;
    LOGGER.info(
        "Zigbee begin: joinedFlag=" + String(gJoinedPersisted)
        + " epRev=" + String(storedEpRevision) + "->" + String(kEndpointDescriptorRevision)
        + " eraseNvs=" + String(eraseZigbeeNvs)
        + " initialized=" + String(Zigbee.initialized())
    );
    if (endpointDescriptorChanged) {
        LOGGER.info(
            "Zigbee endpoint rev " + String(storedEpRevision) + " -> " + String(kEndpointDescriptorRevision)
            + " — erase NVS for climate T+RH interview"
        );
        storeJoinedFlag(false);
        gJoinedPersisted = false;
    } else if (eraseZigbeeNvs) {
        LOGGER.info("No prior Zigbee join — erasing Zigbee NVS");
    }

    if (!gEndpointConfigured) {
        climateEp.presentAsClimateSensor();
        climateEp.setManufacturerAndModel(DeviceIdentity::kManufacturer, DeviceIdentity::kModel);
        // No Power Configuration / battery — MQTT climate is T+RH only.

        climateEp.setMinMaxValue(-40.0f, 85.0f);
        climateEp.setTolerance(0.05f);
        climateEp.setDefaultValue(whtm03Sensor.hasValidReading() ? whtm03Sensor.temperatureC() : 20.0f);

        // Library path (Espressif Temp+Hum examples) — required for 0x0405 in simple descriptor.
        const float defaultHumidityPct = whtm03Sensor.hasValidReading() ? whtm03Sensor.humidityPct() : 50.0f;
        climateEp.addHumiditySensor(0.0f, 100.0f, 1.0f, defaultHumidityPct);
        if (!climateEp.humidityClusterPresent()) {
            LOGGER.error("Humidity 0x0405 missing after addHumiditySensor");
            return false;
        }
        gHumidityClusterReady = true;
        LOGGER.info("Zigbee climate clusters: 0x0402 + 0x0405 (no 0x0001)");

        if (!climateEp.addSwitchToWifiCluster()) {
            LOGGER.error("Failed to add 0xFC00 switch-to-WiFi cluster");
            return false;
        }
        climateEp.onCustomClusterCommand(onCustomClusterCommand);
        gEndpointConfigured = true;
    } else {
        gHumidityClusterReady = true;
    }

    if (!gEndpointRegistered) {
        if (!Zigbee.addEndpoint(&climateEp)) {
            LOGGER.error("Zigbee addEndpoint failed");
            return false;
        }
        gEndpointRegistered = true;
    }

    if (Zigbee.initialized()) {
        if (!Zigbee.started()) {
            Zigbee.start();
        }
        LOGGER.info("Zigbee stack resumed");
    } else if (!Zigbee.begin(ZIGBEE_ROUTER, eraseZigbeeNvs)) {
        LOGGER.error("Zigbee.begin(ZIGBEE_ROUTER) failed");
        return false;
    }
    storeEpRevision(kEndpointDescriptorRevision);

    // Prepare reporting-info entries required by the manual report command,
    // then stop the automatic reporting scheduler so only the explicit 2 s
    // reports from feedSensorValues() are transmitted.
    if (!climateEp.setReporting(0, 30, 0.1f)) {
        LOGGER.error("Failed to create temperature reporting info");
    }
    if (!climateEp.setHumidityReporting(0, 30, 0.1f)) {
        LOGGER.error("Failed to create humidity reporting info");
    }
    disableAutoReporting();

    started = true;
    refreshPairingState(millis());
    LOGGER.info(
        Zigbee.connected()
            ? "Zigbee started (saved network loaded, connected)"
            : "Zigbee started (factory-new/joining)"
    );
    return true;
}

void ZigbeeClimateController::requestPairing() {
    LOGGER.info("Zigbee pairing — local reset / network steering");
    storeJoinedFlag(false);
    gTemperatureBoundOk = false;
    gHumidityBoundOk = false;
    gLastBindAttemptMs = 0;
    statusLed.setPairingActive(true);
    delay(200);
    Zigbee.resetForPairing();
}

void ZigbeeClimateController::startPairing() {
    if (!started) {
        LOGGER.error("startPairing ignored — Zigbee not started");
        return;
    }
    requestPairing();
}

void ZigbeeClimateController::refreshPairingState(unsigned long nowMs) {
    (void)nowMs;
    pairingActive = started && !Zigbee.connected();
    statusLed.setPairingActive(pairingActive);
}

void ZigbeeClimateController::feedSensorValues() {
    // No collect/set/report until join completes — keep radio free for pairing.
    if (!Zigbee.connected() || !gHumidityClusterReady || !whtm03Sensor.hasValidReading()) {
        return;
    }

    const float temperatureC = whtm03Sensor.temperatureC();
    const float humidityPct = whtm03Sensor.humidityPct();

    // Keep the automatic reporting engine stopped even if the coordinator
    // re-enables reporting during its interview/configure-report commands.
    disableAutoReporting();

    climateEp.setTemperature(temperatureC);
    climateEp.setHumidity(humidityPct);

    ensureCoordinatorBinds(millis());

    const bool temperatureOk = climateEp.reportAttrToCoordinator(
        ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
        ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
        gTemperatureBoundOk
    );
    delay(20);
    const bool humidityOk = climateEp.reportAttrToCoordinator(
        ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
        ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID,
        gHumidityBoundOk
    );

    if (temperatureOk && humidityOk) {
        statusLed.pulseActivity();
        LOGGER.info(
            "Zigbee climate OK T=" + String(temperatureC, 2) + "C RH=" + String(humidityPct, 2) + "%"
        );
    } else {
        LOGGER.error(
            "Zigbee climate report T=" + String(temperatureOk) + " RH=" + String(humidityOk)
        );
    }
}

void ZigbeeClimateController::update() {
    if (!started) {
        return;
    }

    const unsigned long nowMs = millis();
    refreshPairingState(nowMs);

    if (radioMode.pairingHoldActive(nowMs)) {
        radioMode.resetPairingHold();
        requestPairing();
        return;
    }

    // During join/pairing: no sensor feed, attribute updates, binds, or Zigbee reports.
    if (!Zigbee.connected()) {
        return;
    }

    if (!gJoinedPersisted) {
        storeJoinedFlag(true);
        LOGGER.info("Zigbee join persisted");
    }

    ensureCoordinatorBinds(nowMs);

    if ((lastReportMs == 0) || ((nowMs - lastReportMs) >= 2000UL)) {
        lastReportMs = nowMs;
        feedSensorValues();
    }
}

void ZigbeeClimateController::stop() {
    if (!started) {
        return;
    }
    Zigbee.stop();
    started = false;
    pairingActive = false;
    gTemperatureBoundOk = false;
    gHumidityBoundOk = false;
    gLastBindAttemptMs = 0;
    statusLed.setPairingActive(false);
    LOGGER.info("Zigbee stopped");
}

bool ZigbeeClimateController::isStarted() const {
    return started;
}

bool ZigbeeClimateController::isPairingActive() const {
    return pairingActive;
}
