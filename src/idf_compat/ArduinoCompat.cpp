#include "Arduino.h"

#include "driver/rmt_tx.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"

namespace {
const char *kTag = "compat";

adc_oneshot_unit_handle_t s_adcHandle = nullptr;
adc_cali_handle_t s_adcCali = nullptr;
adc_attenuation_t s_adcAtten = ADC_11db;
int s_adcBits = 12;
bool s_adcCaliTried = false;

adc_atten_t idfAtten(adc_attenuation_t attenuation) {
    switch (attenuation) {
    case ADC_0db:
        return ADC_ATTEN_DB_0;
    case ADC_2_5db:
        return ADC_ATTEN_DB_2_5;
    case ADC_6db:
        return ADC_ATTEN_DB_6;
    case ADC_11db:
    default:
        return ADC_ATTEN_DB_12;
    }
}

adc_bitwidth_t idfBitwidth(int bits) {
    switch (bits) {
    case 9:
        return ADC_BITWIDTH_9;
    case 10:
        return ADC_BITWIDTH_10;
    case 11:
        return ADC_BITWIDTH_11;
    case 12:
    default:
        return ADC_BITWIDTH_12;
    }
}

void ensureAdcUnit() {
    if (s_adcHandle != nullptr) {
        return;
    }
    adc_oneshot_unit_init_cfg_t initCfg = {};
    initCfg.unit_id = ADC_UNIT_1;
#if defined(ADC_RTC_CLK_SRC_DEFAULT)
    initCfg.clk_src = ADC_RTC_CLK_SRC_DEFAULT;
#endif
    initCfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    if (adc_oneshot_new_unit(&initCfg, &s_adcHandle) != ESP_OK) {
        s_adcHandle = nullptr;
    }
}

void resetCali() {
    if (s_adcCali != nullptr) {
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
        adc_cali_delete_scheme_curve_fitting(s_adcCali);
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
        adc_cali_delete_scheme_line_fitting(s_adcCali);
#endif
        s_adcCali = nullptr;
    }
    s_adcCaliTried = false;
}

void ensureCali() {
    if (s_adcCaliTried) {
        return;
    }
    s_adcCaliTried = true;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cfg = {};
    cfg.unit_id = ADC_UNIT_1;
    cfg.atten = idfAtten(s_adcAtten);
    cfg.bitwidth = idfBitwidth(s_adcBits);
    if (adc_cali_create_scheme_curve_fitting(&cfg, &s_adcCali) != ESP_OK) {
        s_adcCali = nullptr;
    }
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cfg = {};
    cfg.unit_id = ADC_UNIT_1;
    cfg.atten = idfAtten(s_adcAtten);
    cfg.bitwidth = idfBitwidth(s_adcBits);
    if (adc_cali_create_scheme_line_fitting(&cfg, &s_adcCali) != ESP_OK) {
        s_adcCali = nullptr;
    }
#endif
}

// Simple WS2812 (GRB) driver on top of the ESP-IDF RMT copy encoder.
rmt_channel_handle_t s_rgbChannel = nullptr;
rmt_encoder_handle_t s_rgbEncoder = nullptr;
int s_rgbPin = -1;
uint8_t s_lastRgb[3] = {0, 0, 0};

bool ensureRgbChannel(uint8_t pin) {
    if (s_rgbChannel != nullptr) {
        return true;
    }
    rmt_tx_channel_config_t txCfg = {};
    txCfg.clk_src = RMT_CLK_SRC_DEFAULT;
    txCfg.gpio_num = (gpio_num_t)pin;
    txCfg.mem_block_symbols = 64;
    txCfg.resolution_hz = 10000000;  // 0.1 us per tick
    txCfg.trans_queue_depth = 4;
    if (rmt_new_tx_channel(&txCfg, &s_rgbChannel) != ESP_OK) {
        s_rgbChannel = nullptr;
        return false;
    }
    rmt_copy_encoder_config_t copyCfg = {};
    if (rmt_new_copy_encoder(&copyCfg, &s_rgbEncoder) != ESP_OK) {
        rmt_del_channel(s_rgbChannel);
        s_rgbChannel = nullptr;
        return false;
    }
    if (rmt_enable(s_rgbChannel) != ESP_OK) {
        rmt_del_encoder(s_rgbEncoder);
        rmt_del_channel(s_rgbChannel);
        s_rgbChannel = nullptr;
        s_rgbEncoder = nullptr;
        return false;
    }
    s_rgbPin = pin;
    s_lastRgb[0] = s_lastRgb[1] = s_lastRgb[2] = 0;
    s_lastRgb[0] = 0xFF;
    s_lastRgb[1] = 0xFF;
    s_lastRgb[2] = 0xFF;  // force first write
    return true;
}
}  // namespace

void analogReadResolution(uint8_t bits) {
    if (bits >= 9 && bits <= 12) {
        s_adcBits = bits;
        resetCali();
    }
}

void analogSetAttenuation(adc_attenuation_t attenuation) {
    if (s_adcAtten != attenuation) {
        s_adcAtten = attenuation;
        resetCali();
    }
}

int digitalPinToAnalogChannel(int pin) {
    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;
    if (adc_oneshot_io_to_channel(pin, &unit, &channel) != ESP_OK) {
        return -1;
    }
    if (unit != ADC_UNIT_1) {
        return -1;
    }
    return (int)channel;
}

uint32_t analogReadMilliVolts(int pin) {
    ensureAdcUnit();
    if (s_adcHandle == nullptr) {
        return 0;
    }
    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;
    if (adc_oneshot_io_to_channel(pin, &unit, &channel) != ESP_OK || unit != ADC_UNIT_1) {
        return 0;
    }
    adc_oneshot_chan_cfg_t chanCfg = {};
    chanCfg.atten = idfAtten(s_adcAtten);
    chanCfg.bitwidth = idfBitwidth(s_adcBits);
    if (adc_oneshot_config_channel(s_adcHandle, channel, &chanCfg) != ESP_OK) {
        return 0;
    }
    int raw = 0;
    if (adc_oneshot_read(s_adcHandle, channel, &raw) != ESP_OK) {
        return 0;
    }
    ensureCali();
    int voltage = 0;
    if (s_adcCali != nullptr && adc_cali_raw_to_voltage(s_adcCali, raw, &voltage) == ESP_OK) {
        return voltage > 0 ? (uint32_t)voltage : 0;
    }
    // Fallback without eFuse calibration: 12-bit scale at ~3.1 V full scale.
    const int maxRaw = (1 << s_adcBits) - 1;
    return (uint32_t)((int64_t)raw * 3100 / (maxRaw > 0 ? maxRaw : 1));
}

int analogRead(int pin) {
    ensureAdcUnit();
    if (s_adcHandle == nullptr) {
        return 0;
    }
    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;
    if (adc_oneshot_io_to_channel(pin, &unit, &channel) != ESP_OK || unit != ADC_UNIT_1) {
        return 0;
    }
    adc_oneshot_chan_cfg_t chanCfg = {};
    chanCfg.atten = idfAtten(s_adcAtten);
    chanCfg.bitwidth = idfBitwidth(s_adcBits);
    if (adc_oneshot_config_channel(s_adcHandle, channel, &chanCfg) != ESP_OK) {
        return 0;
    }
    int raw = 0;
    if (adc_oneshot_read(s_adcHandle, channel, &raw) != ESP_OK) {
        return 0;
    }
    return raw;
}

void rgbLedWrite(uint8_t pin, uint8_t red, uint8_t green, uint8_t blue) {
    // WS2812 expects GRB byte order.
    if (s_rgbChannel != nullptr && s_rgbPin == (int)pin && s_lastRgb[0] == green
        && s_lastRgb[1] == red && s_lastRgb[2] == blue) {
        return;
    }
    if (!ensureRgbChannel(pin)) {
        return;
    }
    rmt_symbol_word_t symbols[25] = {};
    const uint8_t color[3] = {green, red, blue};
    int idx = 0;
    for (int c = 0; c < 3; ++c) {
        for (int bit = 7; bit >= 0; --bit) {
            const bool one = ((color[c] >> bit) & 1) != 0;
            // 10 MHz ticks: 0.1 us/tick. 0 bit = 0.4us high + 0.85us low;
            // 1 bit = 0.8us high + 0.45us low (WS2812 timing).
            symbols[idx].level0 = 1;
            symbols[idx].duration0 = one ? 8 : 4;
            symbols[idx].level1 = 0;
            symbols[idx].duration1 = one ? 5 : 9;
            idx++;
        }
    }
    // Reset/latch: >50 us low.
    symbols[idx].level0 = 0;
    symbols[idx].duration0 = 300;
    symbols[idx].level1 = 0;
    symbols[idx].duration1 = 300;

    rmt_transmit_config_t txConfig = {};
    txConfig.loop_count = 0;
    if (rmt_transmit(s_rgbChannel, s_rgbEncoder, symbols, sizeof(symbols), &txConfig) == ESP_OK) {
        rmt_tx_wait_all_done(s_rgbChannel, 100);
        s_lastRgb[0] = green;
        s_lastRgb[1] = red;
        s_lastRgb[2] = blue;
    }
}
