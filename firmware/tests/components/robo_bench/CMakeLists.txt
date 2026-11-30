if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    idf_build_set_property(COMPILE_DEFINITIONS "LV_CONF_PATH=${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" APPEND)
endif()

idf_component_register(
    SRCS
        "bench_i2s.c"
        "bench_oled.c"
    INCLUDE_DIRS "include" "."
    REQUIRES
        driver
        esp_timer
        lvgl
)
