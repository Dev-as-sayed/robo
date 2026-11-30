#pragma once

#include <stddef.h>

#include "esp_err.h"

esp_err_t device_identity_init(void);
const char *device_identity_id(void);
const char *device_identity_short_id(void);
const char *device_identity_firmware_version(void);
