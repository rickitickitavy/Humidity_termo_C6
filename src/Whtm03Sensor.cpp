#include "Whtm03Sensor.h"
#include "Logger.h"
#include "pins.h"

Whtm03Sensor whtm03Sensor;

namespace {
constexpr float kDallasDisconnectedC = -127.0f;
}

Whtm03Sensor::Whtm03Sensor()
    : oneWire(kDs18b20Pin),
      dallasSensors(&oneWire) {}

float Whtm03Sensor::readPinVolts(int pin) const {
    if (digitalPinToAnalogChannel(pin) < 0) {
        return NAN;
    }
    double sumMilliVolts = 0.0;
    for (int sampleIndex = 0; sampleIndex < kAdcBurstCount; sampleIndex++) {
        sumMilliVolts += (double)analogReadMilliVolts(pin);
    }
    return (float)((sumMilliVolts / (double)kAdcBurstCount) / 1000.0);
}

float Whtm03Sensor::humidityFromVolts(float volts) const {
    float humidityPct = volts / kHumidityVoltsPerPercent;
    if (humidityPct < 0.0f) {
        humidityPct = 0.0f;
    }
    if (humidityPct > 100.0f) {
        humidityPct = 100.0f;
    }
    return humidityPct;
}

float Whtm03Sensor::temperatureFromVolts(float volts) const {
    float temperatureC =
        kTemperatureMinC + (volts / kFullScaleVolts) * kTemperatureSpanC;
    if (temperatureC < kTemperatureMinC) {
        temperatureC = kTemperatureMinC;
    }
    if (temperatureC > (kTemperatureMinC + kTemperatureSpanC)) {
        temperatureC = kTemperatureMinC + kTemperatureSpanC;
    }
    return temperatureC;
}

void Whtm03Sensor::beginDs18b20() {
    dallasSensors.begin();
    dallasSensors.setWaitForConversion(false);
    dallasSensors.setResolution(12);

    const int deviceCount = dallasSensors.getDeviceCount();
    dallasPresentFlag = deviceCount > 0;
    if (!dallasPresentFlag) {
        LOGGER.info(
            "DS18B20 not found on GPIO" + String(kDs18b20Pin)
            + " — using WHTM-03 analog temperature"
        );
        return;
    }

    DeviceAddress deviceAddress;
    if (!dallasSensors.getAddress(deviceAddress, 0)) {
        LOGGER.warning("DS18B20 counted but address read failed — using analog temperature");
        dallasPresentFlag = false;
        return;
    }

    LOGGER.info(
        "DS18B20 present on GPIO" + String(kDs18b20Pin)
        + " (count=" + String(deviceCount) + ") — preferred for temperature"
    );
    dallasSensors.requestTemperatures();
    dallasConversionPending = true;
    dallasConversionStartMs = millis();
}

void Whtm03Sensor::serviceDs18b20() {
    if (!dallasPresentFlag) {
        return;
    }

    const unsigned long conversionMs = dallasSensors.millisToWaitForConversion(
        dallasSensors.getResolution()
    );
    if (dallasConversionPending) {
        if ((millis() - dallasConversionStartMs) < conversionMs) {
            return;
        }
        const float temperatureC = dallasSensors.getTempCByIndex(0);
        dallasConversionPending = false;
        if (temperatureC > kDallasDisconnectedC + 0.5f) {
            lastDallasTemperatureC = temperatureC;
        } else {
            LOGGER.warning("DS18B20 read failed — keeping last good / analog fallback for sample");
        }
    }

    if (!dallasConversionPending) {
        dallasSensors.requestTemperatures();
        dallasConversionPending = true;
        dallasConversionStartMs = millis();
    }
}

float Whtm03Sensor::readTemperatureSampleC(float analogTemperatureVolts) {
    if (dallasPresentFlag && !isnan(lastDallasTemperatureC)) {
        return lastDallasTemperatureC;
    }
    return temperatureFromVolts(analogTemperatureVolts);
}

void Whtm03Sensor::pushMeasure(float humidityVolts, float temperatureC) {
    if (windowFillCount >= kWindowMeasureCount) {
        return;
    }
    humidityVoltSamples[windowFillCount] = humidityVolts;
    temperatureCSamples[windowFillCount] = temperatureC;
    windowFillCount++;
    if (windowFillCount >= kWindowMeasureCount) {
        commitWindowAverage();
    }
}

void Whtm03Sensor::commitWindowAverage() {
    double humiditySumVolts = 0.0;
    double temperatureSumC = 0.0;
    for (int measureIndex = 0; measureIndex < kWindowMeasureCount; measureIndex++) {
        humiditySumVolts += (double)humidityVoltSamples[measureIndex];
        temperatureSumC += (double)temperatureCSamples[measureIndex];
    }
    const float humidityAvgVolts =
        (float)(humiditySumVolts / (double)kWindowMeasureCount);
    lastHumidityPct = humidityFromVolts(humidityAvgVolts);
    lastTemperatureC = (float)(temperatureSumC / (double)kWindowMeasureCount);
    readingValid = true;
    windowFillCount = 0;

    String temperatureSource = dallasPresentFlag ? "DS18B20" : "analog";
    LOGGER.info(
        "Climate 2s avg H=" + String(humidityAvgVolts, 3) + " V ("
        + String(lastHumidityPct, 2) + " RH) T=" + String(lastTemperatureC, 2)
        + " C (" + temperatureSource + ")"
    );
}

void Whtm03Sensor::begin() {
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);

    LOGGER.info(
        "WHTM-03 ADC init humidityPin=" + String(kWhtm03HumidityAdcPin)
        + " temperaturePin=" + String(kWhtm03TemperatureAdcPin)
        + " window=2s step=0.2s"
    );

    beginDs18b20();

    const bool humidityAdcOk = digitalPinToAnalogChannel(kWhtm03HumidityAdcPin) >= 0;
    const bool temperatureAdcOk = digitalPinToAnalogChannel(kWhtm03TemperatureAdcPin) >= 0;
    if (!humidityAdcOk) {
        LOGGER.error(
            "WHTM-03 humidity GPIO" + String(kWhtm03HumidityAdcPin)
            + " is NOT an ADC pin on ESP32-C6 (ADC only GPIO0..6). Rewire humidity out."
        );
        sensorAvailable = false;
        readingValid = false;
        return;
    }
    if (!dallasPresentFlag && !temperatureAdcOk) {
        LOGGER.error(
            "WHTM-03 temperature GPIO" + String(kWhtm03TemperatureAdcPin)
            + " is NOT an ADC pin and DS18B20 is absent."
        );
        sensorAvailable = false;
        readingValid = false;
        return;
    }

    pinMode(kWhtm03HumidityAdcPin, INPUT);
    if (temperatureAdcOk) {
        pinMode(kWhtm03TemperatureAdcPin, INPUT);
    }

    sensorAvailable = true;
    readingValid = false;
    windowFillCount = 0;
    lastMeasureMs = 0;
    LOGGER.info("Climate accumulating first 2 s average...");
}

void Whtm03Sensor::update() {
    if (!sensorAvailable) {
        return;
    }

    serviceDs18b20();

    const unsigned long nowMs = millis();
    if (lastMeasureMs != 0 && (nowMs - lastMeasureMs) < kMeasureIntervalMs) {
        return;
    }
    lastMeasureMs = nowMs;

    const float humidityVolts = readPinVolts(kWhtm03HumidityAdcPin);
    float analogTemperatureVolts = 0.0f;
    if (!dallasPresentFlag || isnan(lastDallasTemperatureC)) {
        analogTemperatureVolts = readPinVolts(kWhtm03TemperatureAdcPin);
    }
    const float temperatureSampleC = readTemperatureSampleC(analogTemperatureVolts);
    pushMeasure(humidityVolts, temperatureSampleC);
}

bool Whtm03Sensor::available() const {
    return sensorAvailable;
}

bool Whtm03Sensor::hasValidReading() const {
    return sensorAvailable && readingValid;
}

bool Whtm03Sensor::ds18b20Present() const {
    return dallasPresentFlag;
}

float Whtm03Sensor::temperatureC() const {
    return lastTemperatureC;
}

float Whtm03Sensor::humidityPct() const {
    return lastHumidityPct;
}
