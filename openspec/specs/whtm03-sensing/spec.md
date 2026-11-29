# whtm03-sensing Specification

## Purpose

Provide reliable ambient temperature and relative humidity readings from a WHTM-03 analog sensor for the rest of the firmware to display and report.

## Requirements

### Requirement: WHTM-03 ADC initialization
The firmware SHALL configure the ESP32 ADC (12-bit, `ADC_11db`) for the humidity GPIO (and analog temperature GPIO when used) at boot.

#### Scenario: Boot
- **WHEN** the sensor module begins
- **THEN** the firmware prepares humidity ADC on GPIO5 and probes DS18B20 on GPIO4

### Requirement: DS18B20 preferred temperature
If a DS18B20 is detected on GPIO4, the firmware SHALL use it for temperature instead of the WHTM-03 analog temperature output. Humidity SHALL always come from the WHTM-03 humidity ADC.

#### Scenario: DS18B20 present
- **WHEN** at least one DS18B20 responds on GPIO4 at boot
- **THEN** temperature samples for the 2 s average come from DS18B20

#### Scenario: DS18B20 absent
- **WHEN** no DS18B20 is found on GPIO4
- **THEN** temperature samples come from WHTM-03 analog temperature on GPIO6

### Requirement: Temperature and humidity readings
The firmware SHALL sample every **0.2 s**, accumulate measures for **2 s** (10 samples), then set each channel’s reported value to the **average** of that window.
- humidity: average of WHTM-03 humidity volts, then `RH% = V_h / 0.03`
- temperature: average of °C samples from DS18B20 or from analog map `T°C = -20 + (V_t / 3) × 100`

#### Scenario: Window average
- **WHEN** 10 measures at 0.2 s spacing have been collected
- **THEN** the firmware updates temperature and humidity from that window average and starts the next window

#### Scenario: ADC reads
- **WHEN** an analog pin is sampled for one measure
- **THEN** the firmware uses `analogReadMilliVolts` (not `analogRead`)
