#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "protocol.h"

esp_err_t ota_init(void);
void ota_confirm_boot(void);
void ota_handle_available(const robo_ota_info_t *info);
void ota_request_check(void);
bool ota_is_running(void);
