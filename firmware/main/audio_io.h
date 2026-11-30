#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

esp_err_t audio_io_init(void);
size_t audio_io_read_mic(int16_t *frames, size_t frame_count, TickType_t timeout);
bool audio_io_playback_start(int sample_rate);
size_t audio_io_playback_write(const uint8_t *data, size_t length);
void audio_io_playback_end(void);
void audio_io_playback_stop(void);
bool audio_io_playback_active(void);
esp_err_t audio_io_play_tone(uint32_t frequency_hz, uint32_t duration_ms);
void audio_io_set_volume(uint8_t percent);
uint8_t audio_io_get_volume(void);
