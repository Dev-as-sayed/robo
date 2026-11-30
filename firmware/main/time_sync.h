#pragma once

#include <stdbool.h>

#include "esp_err.h"

esp_err_t time_sync_start(void);
bool time_sync_is_valid(void);
