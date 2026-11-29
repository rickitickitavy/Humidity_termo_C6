#pragma once

// WHTM-03 analog outs — operator: humidity=GPIO5, temperature=GPIO6
// ESP32-C6 ADC is only on GPIO0..GPIO6.
constexpr int kWhtm03HumidityAdcPin = 5;
constexpr int kWhtm03TemperatureAdcPin = 6;

// DS18B20 OneWire data — operator: GPIO4 (preferred over analog temperature when present)
constexpr int kDs18b20Pin = 4;
