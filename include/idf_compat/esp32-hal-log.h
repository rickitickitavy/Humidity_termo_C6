#pragma once

#include <esp_log.h>

// Function-call form only: ESP_LOGx macros expand to if/else and break
// unbraced ifs in the vendored Arduino Zigbee sources.
#ifndef log_e
#define log_e(format, ...)                                                                         \
    do {                                                                                           \
        esp_log_write(ESP_LOG_ERROR, "arduino", format "\n", ##__VA_ARGS__);                       \
    } while (0)
#endif
#ifndef log_w
#define log_w(format, ...)                                                                         \
    do {                                                                                           \
        esp_log_write(ESP_LOG_WARN, "arduino", format "\n", ##__VA_ARGS__);                        \
    } while (0)
#endif
#ifndef log_i
#define log_i(format, ...)                                                                         \
    do {                                                                                           \
        esp_log_write(ESP_LOG_INFO, "arduino", format "\n", ##__VA_ARGS__);                        \
    } while (0)
#endif
#ifndef log_d
#define log_d(format, ...)                                                                         \
    do {                                                                                           \
        esp_log_write(ESP_LOG_DEBUG, "arduino", format "\n", ##__VA_ARGS__);                       \
    } while (0)
#endif
#ifndef log_v
#define log_v(format, ...)                                                                         \
    do {                                                                                           \
        esp_log_write(ESP_LOG_VERBOSE, "arduino", format "\n", ##__VA_ARGS__);                     \
    } while (0)
#endif
