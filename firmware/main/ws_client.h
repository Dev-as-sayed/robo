#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t ws_client_start(void);
bool ws_client_is_ready(void);
bool ws_client_send_text(const char *text, size_t length);
bool ws_client_send_audio(const uint8_t *data, size_t length);
bool ws_client_send_audio_start(const char *turn_id);
bool ws_client_send_audio_end(const char *turn_id);
bool ws_client_send_button(const char *name, bool pressed);
