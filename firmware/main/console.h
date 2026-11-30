#pragma once

#include <stddef.h>

#include "esp_err.h"

esp_err_t console_init(void);
void console_get_message(char *out, size_t out_len);
