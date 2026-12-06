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
#include "esp_zigbee.h"
#include "ezbee/zcl/cluster/custom.h"
#include "ezbee/zdo/zdo_bind_mgmt.h"
#include "ezbee/nwk.h"
#include "ezbee/core.h"
#include "ezbee/zha.h"

namespace {
constexpr uint8_t kClimateEndpoint = 1;
constexpr uint8_t kCoordinatorEndpoint = 1;
constexpr uint16_t kSwitchToWifiClusterId = 0xFC00;
constexpr uint8_t kSwitchToWifiCommandId = 0x01;
constexpr uint8_t kEndpointDescriptorRevision = 5;
constexpr char kZigbeePrefsNamespace[] = "zb_join";
constexpr char kZigbeeJoinedKey[] = "joined";
constexpr char kZigbeeEpRevKey[] = "ep_rev";

class ClimateZigbeeEp : public ZigbeeTempSensor {
public:
    explicit ClimateZigbeeEp(uint8_t endpoint) : ZigbeeTempSensor(endpoint) {
        _device_id = EZB_ZHA_TEMPERATURE_SENSOR_DEVICE_ID;
        _ep_config.app_device_id = EZB_ZHA_TEMPERATURE_SENSOR_DEVICE_ID;
    }

    void presentAsClimateSensor() {
        _device_id = EZB_ZHA_TEMPERATURE_SENSOR_DEVICE_ID;
        _ep_config.app_device_id = EZB_ZHA_TEMPERATURE_SENSOR_DEVICE_ID;
        if (_ep_desc != nullptr) {
            ezb_af_ep_desc_set_app_device_id(_ep_desc, EZB_ZHA_TEMPERATURE_SENSOR_DEVICE_ID);
        }
    }

    bool humidityClusterPresent() const {
        return getEpClusterDesc(EZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT, EZB_ZCL_CLUSTER_SERVER) != nullptr;
    }

    bool powerConfigClusterPresent() const {
        return getEpClusterDesc(EZB_ZCL_CLUSTER_ID_POWER_CONFIG, EZB_ZCL_CLUSTER_SERVER) != nullptr;
    }

    bool addSwitchToWifiCluster() {
        if (!requireBeforeAddEndpoint("addSwitchToWifiCluster")) {
            return false;
        }
        ezb_zcl_custom_cluster_config_t customConfig = {
            .cluster_id = kSwitchToWifiClusterId,
            .init_func = nullptr,
            .deinit_func = nullptr,
        };
        ezb_zcl_cluster_desc_t customCluster =
            ezb_zcl_custom_create_cluster_desc(&customConfig, EZB_ZCL_CLUSTER_SERVER);
        if (customCluster == nullptr || _ep_desc == nullptr) {
            return false;
        }
        return ezb_af_endpoint_add_cluster_desc(_ep_desc, customCluster) == EZB_ERR_NONE;
    }

    // Prefer binding-table destination after local bind; fall back to coordinator short addr.
    bool reportAttrToCoordinator(uint16_t clusterId, uint16_t attrId, bool useBindingTable) {
        ezb_zcl_report_attr_cmd_t reportCmd;
        memset(&reportCmd, 0, sizeof(reportCmd));
        if (useBindingTable) {
            ezb_address_set_none(&reportCmd.cmd_ctrl.dst_addr);
        } else {
            ezb_address_set_short(&reportCmd.cmd_ctrl.dst_addr, 0x0000);
            reportCmd.cmd_ctrl.dst_ep = kCoordinatorEndpoint;
        }
        reportCmd.cmd_ctrl.src_ep = _endpoint;
        reportCmd.cmd_ctrl.cluster_id = clusterId;
        reportCmd.cmd_ctrl.manuf_code = EZB_ZCL_STD_MANUF_CODE;
        reportCmd.cmd_ctrl.fc.direction = EZB_ZCL_CMD_DIRECTION_TO_CLI;
        reportCmd.payload.attr_id = attrId;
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

void onBindResult(const ezb_zdp_bind_req_result_t *result, void *userCtx) {
    const uint16_t clusterId = static_cast<uint16_t>(reinterpret_cast<uintptr_t>(userCtx));
    if (result == nullptr || result->error != EZB_ERR_NONE) {
        LOGGER.error("Zigbee bind cluster 0x" + String(clusterId, HEX) + " failed");
        return;
    }
    if (result->rsp != nullptr && result->rsp->status == 0) {
        LOGGER.info("Zigbee bind cluster 0x" + String(clusterId, HEX) + " → coordinator OK");
        if (clusterId == EZB_ZCL_CLUSTER_ID_TEMPERATURE_MEASUREMENT) {
            gTemperatureBoundOk = true;
        } else if (clusterId == EZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT) {
            gHumidityBoundOk = true;
        }
        return;
    }
    LOGGER.error(
        "Zigbee bind cluster 0x" + String(clusterId, HEX) + " status="
        + String(result->rsp != nullptr ? result->rsp->status : 0xff)
    );
}

// Local binding table: our T/RH server clusters → coordinator IEEE
// (Espressif: ADDR_MODE_NONE reports require APS bind; see esp-zigbee-sdk #344).
void bindClusterToCoordinator(uint16_t clusterId) {
    ezb_extaddr_t coordinatorIeee;
    if (ezb_address_extended_by_short(0x0000, &coordinatorIeee) != EZB_ERR_NONE) {
        LOGGER.error("Failed to resolve coordinator IEEE for bind");
        return;
    }

    ezb_zdo_bind_req_t bindReq;
    memset(&bindReq, 0, sizeof(bindReq));
    // Binding entry is stored on this device — Bind_req is addressed to ourselves.
    bindReq.dst_nwk_addr = ezb_nwk_get_short_address();
    ezb_get_extended_address(&bindReq.field.src_addr);
    bindReq.field.src_ep = kClimateEndpoint;
    bindReq.field.cluster_id = clusterId;
    bindReq.field.dst_addr_mode = 0x03;
    bindReq.field.dst_addr.extended_addr = coordinatorIeee;
    bindReq.field.dst_ep = kCoordinatorEndpoint;
    bindReq.cb = onBindResult;
    bindReq.user_ctx = reinterpret_cast<void *>(static_cast<uintptr_t>(clusterId));

    if (!esp_zigbee_lock_acquire(portMAX_DELAY)) {
        LOGGER.error("Zigbee lock failed for bind");
        return;
    }
    const ezb_err_t ret = ezb_zdo_bind_req(&bindReq);
    esp_zigbee_lock_release();
    if (ret != EZB_ERR_NONE) {
        LOGGER.error("ezb_zdo_bind_req cluster 0x" + String(clusterId, HEX) + " err=0x" + String(ret, HEX));
    } else {
        LOGGER.info("Requested bind cluster 0x" + String(clusterId, HEX) + " → coordinator");
    }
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
        bindClusterToCoordinator(EZB_ZCL_CLUSTER_ID_TEMPERATURE_MEASUREMENT);
    }
    if (!gHumidityBoundOk) {
        bindClusterToCoordinator(EZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT);
    }
}

void onCustomClusterCommand(const ezb_zcl_manuf_spec_cmd_message_t *message) {
    if (message == nullptr || message->in.header == nullptr) {
        return;
    }
    if (message->info.cluster_id != kSwitchToWifiClusterId) {
        return;
    }
    if (message->in.header->cmd_id != kSwitchToWifiCommandId) {
        return;
    }
    LOGGER.info("ZCL switch-to-WiFi command received");
    statusLed.pulseActivity();
    if (gSwitchToWifiCallback != nullptr) {
        gSwitchToWifiCallback();
    }
}
}

ZigbeeClimateController zigbeeClimateController;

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

    if (!Zigbee.role(ZIGBEE_ROUTER, eraseZigbeeNvs)) {
        if (!Zigbee.role(ZIGBEE_ROUTER, true)) {
            LOGGER.error("Zigbee.role failed");
            return false;
        }
    }
    Zigbee.setRouterRejoinRequired(true);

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
    if (climateEp.powerConfigClusterPresent()) {
        LOGGER.error("Power Configuration 0x0001 must not be present");
        return false;
    }
    gHumidityClusterReady = true;
    LOGGER.info("Zigbee climate clusters: 0x0402 + 0x0405 (no 0x0001)");

    if (!climateEp.addSwitchToWifiCluster()) {
        LOGGER.error("Failed to add 0xFC00 switch-to-WiFi cluster");
        return false;
    }
    climateEp.onCustomClusterCommand(onCustomClusterCommand);

    if (!Zigbee.addEndpoint(&climateEp) || !Zigbee.begin()) {
        LOGGER.error("Zigbee addEndpoint/begin failed");
        return false;
    }
    storeEpRevision(kEndpointDescriptorRevision);

    climateEp.setReporting(0, 30, 0.1f);
    climateEp.setHumidityReporting(0, 30, 0.1f);

    started = true;
    refreshPairingState(millis());
    LOGGER.info(Zigbee.connected() ? "Zigbee started (joined)" : "Zigbee started (joining)");
    return true;
}

void ZigbeeClimateController::requestPairing() {
    LOGGER.info("Zigbee pairing — factoryReset");
    storeJoinedFlag(false);
    gTemperatureBoundOk = false;
    gHumidityBoundOk = false;
    gLastBindAttemptMs = 0;
    statusLed.setPairingActive(true);
    delay(200);
    Zigbee.factoryReset(true);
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

    climateEp.setTemperature(temperatureC);
    climateEp.setHumidity(humidityPct);

    ensureCoordinatorBinds(millis());

    const bool temperatureOk = climateEp.reportAttrToCoordinator(
        EZB_ZCL_CLUSTER_ID_TEMPERATURE_MEASUREMENT,
        EZB_ZCL_ATTR_TEMPERATURE_MEASUREMENT_MEASURED_VALUE_ID,
        gTemperatureBoundOk
    );
    delay(20);
    const bool humidityOk = climateEp.reportAttrToCoordinator(
        EZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
        EZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_MEASURED_VALUE_ID,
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
