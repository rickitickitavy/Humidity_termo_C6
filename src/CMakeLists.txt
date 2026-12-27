set(APP_SRCS
    "main.cpp"
    "Logger.cpp"
    "MqttClient.cpp"
    "ParamDescriptor.cpp"
    "RadioMode.cpp"
    "SettingsManager.cpp"
    "SettingsNavigator.cpp"
    "StatusLed.cpp"
    "WebServerController.cpp"
    "Whtm03Sensor.cpp"
    "WiFiController.cpp"
    "ZigbeeClimateController.cpp"
    "idf_compat/ArduinoCompat.cpp"
    "idf_compat/WiFiCompat.cpp"
    "idf_compat/SensorCompat.cpp"
)

idf_component_register(
    SRCS ${APP_SRCS}
    INCLUDE_DIRS "../include" "../include/idf_compat" "."
    REQUIRES
        arduino_zigbee
        espressif__esp-zboss-lib
        espressif__esp-zigbee-lib
        driver
        esp_wifi
        esp_netif
        esp_event
        esp_http_server
        esp_adc
        mqtt
        nvs_flash
        app_update
        esp_partition
        spi_flash
        esp_timer
        esp_driver_rmt
        lwip
        esp_hw_support
        esp_rom
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE ZIGBEE_MODE_ZCZR=1)
