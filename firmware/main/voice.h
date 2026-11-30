#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t voice_init(void);
void voice_button_pressed(void);
void voice_button_released(void);
void voice_handle_state(const char *state, const char *turn_id);
void voice_handle_tts_start(int sample_rate);
void voice_handle_tts_audio(const uint8_t *data, size_t length);
void voice_handle_tts_end(void);
void voice_handle_disconnect(void);
void voice_handle_mute(bool muted);
