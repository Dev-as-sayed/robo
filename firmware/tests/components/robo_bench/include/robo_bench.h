#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t bench_speaker_init(uint32_t sample_rate_hz);
esp_err_t bench_speaker_write_stereo(const int16_t *samples, size_t frames);
void bench_speaker_deinit(void);

esp_err_t bench_duplex_init(uint32_t sample_rate_hz);
esp_err_t bench_duplex_read_mono(
    int16_t *mono,
    size_t max_frames,
    size_t *frames_read,
    uint32_t timeout_ms
);
esp_err_t bench_duplex_write_mono(const int16_t *mono, size_t frames);
void bench_duplex_deinit(void);

esp_err_t bench_oled_init(void);
void bench_oled_set_status(const char *title, const char *state, int level_percent);
void bench_oled_set_level(int level_percent);
void bench_oled_set_lines(const char *line1, const char *line2);
