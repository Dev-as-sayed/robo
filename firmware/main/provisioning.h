#pragma once

#include <stdbool.h>

#include "esp_err.h"

esp_err_t provisioning_init(void);
esp_err_t provisioning_ensure(void);
bool provisioning_is_active(void);
void provisioning_notify(const char *status);
void provisioning_ws_ready(void);
void provisioning_auth_failed(void);
