#pragma once

namespace DeviceIdentity {
constexpr const char *kManufacturer = "HumidityTermo";
// Zigbee modelId + MQTT HA model — climate T+RH sensor (not temperature-only).
constexpr const char *kModel = "Humidity_termo_C6";
constexpr const char *kHaDeviceClassTemperature = "temperature";
constexpr const char *kHaDeviceClassHumidity = "humidity";
}
