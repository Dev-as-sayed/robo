if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    idf_build_set_property(COMPILE_DEFINITIONS "LV_CONF_PATH=${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" APPEND)
endif()

idf_component_register(
    SRCS
        "app_main.c"
        "app_state.c"
        "audio_io.c"
        "buttons.c"
        "config_store.c"
        "console.c"
        "device_identity.c"
        "display.c"
        "led.c"
        "ota.c"
        "protocol.c"
        "provisioning.c"
        "reminders.c"
        "time_sync.c"
        "ui.c"
        "voice.c"
        "wifi_manager.c"
        "ws_client.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        app_update
        bt
        console
        driver
        esp_adc
        esp_event
        esp_http_client
        esp_https_ota
        esp_netif
        esp-tls
        esp_timer
        esp_wifi
        esp_websocket_client
        esp-sr
        json
        led_strip
        lvgl
        mbedtls
        nvs_flash
        spi_flash
)
