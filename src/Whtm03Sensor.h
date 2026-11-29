#pragma once

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

class Whtm03Sensor {
public:
    Whtm03Sensor();

    void begin();
    void update();

    bool available() const;
    bool hasValidReading() const;
    bool ds18b20Present() const;
    float temperatureC() const;
    float humidityPct() const;

private:
    /** Take one measure every 200 ms. */
    static constexpr unsigned long kMeasureIntervalMs = 200;
    /** Average over a 2 s window → 10 measures. */
    static constexpr int kWindowMeasureCount = 10;
    static constexpr int kAdcBurstCount = 4;
    /** WHTM-03 0–3 V full-scale mapping. */
    static constexpr float kFullScaleVolts = 3.0f;
    static constexpr float kHumidityVoltsPerPercent = 0.03f;
    static constexpr float kTemperatureMinC = -20.0f;
    static constexpr float kTemperatureSpanC = 100.0f;

    float readPinVolts(int pin) const;
    float humidityFromVolts(float volts) const;
    float temperatureFromVolts(float volts) const;
    void beginDs18b20();
    void serviceDs18b20();
    float readTemperatureSampleC(float analogTemperatureVolts);
    void pushMeasure(float humidityVolts, float temperatureC);
    void commitWindowAverage();

    OneWire oneWire;
    DallasTemperature dallasSensors;
    bool dallasPresentFlag = false;
    bool dallasConversionPending = false;
    unsigned long dallasConversionStartMs = 0;
    float lastDallasTemperatureC = NAN;

    bool sensorAvailable = false;
    bool readingValid = false;
    float lastTemperatureC = 0.0f;
    float lastHumidityPct = 0.0f;
    unsigned long lastMeasureMs = 0;

    float humidityVoltSamples[kWindowMeasureCount] = {};
    float temperatureCSamples[kWindowMeasureCount] = {};
    int windowFillCount = 0;
};

extern Whtm03Sensor whtm03Sensor;
