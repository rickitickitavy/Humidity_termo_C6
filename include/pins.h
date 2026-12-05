#pragma once

// WHTM-03 analog outs — operator: humidity=GPIO5, temperature=GPIO6
// ESP32-C6 ADC is only on GPIO0..GPIO6.
constexpr int kWhtm03HumidityAdcPin = 5;
constexpr int kWhtm03TemperatureAdcPin = 6;

// DS18B20 OneWire data — operator: GPIO4 (preferred over analog temperature when present)
constexpr int kDs18b20Pin = 4;

// Radio mode / pairing (internal pulldown): GPIO2 High=WiFi, Low=Zigbee; GPIO1 High 5s=pairing
constexpr int kRadioModePin = 2;
constexpr int kZigbeePairingPin = 1;

// ESP32-C6 SuperMini onboard LEDs
constexpr int kBlueStatusLedPin = 15;
constexpr int kRgbLedPin = 8;
