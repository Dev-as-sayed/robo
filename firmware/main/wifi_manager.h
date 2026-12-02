#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

esp_err_t wifi_manager_init(void);
esp_err_t wifi_manager_start(void);
bool wifi_manager_is_connected(void);
bool wifi_manager_is_started(void);
esp_err_t wifi_manager_reconfigure(void);
esp_err_t wifi_manager_wait_connected(TickType_t timeout);
int wifi_manager_get_rssi(void);
void wifi_manager_request_reconnect(void);
