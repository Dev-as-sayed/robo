#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "bench_config.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "robo_bench.h"

static const char *TAG = "mic_loopback";

static int rms_to_percent(int rms)
{
    if (rms <= 0) {
        return 0;
    }

    float db = 20.0f * log10f((float)rms / 32768.0f);
    float percent = (db + 60.0f) * 100.0f / 60.0f;
    if (percent < 0.0f) {
        percent = 0.0f;
    }
    if (percent > 100.0f) {
        percent = 100.0f;
    }

    return (int)percent;
}

static int compute_rms(const int16_t *samples, size_t count)
{
    if (samples == NULL || count == 0) {
        return 0;
    }

    uint64_t sum = 0;
    for (size_t index = 0; index < count; index++) {
        int32_t value = samples[index];
        sum += (uint64_t)(value * value);
    }

    return (int)sqrtf((float)sum / (float)count);
}

void app_main(void)
{
    ESP_LOGI(
        TAG,
        "loopback: %d Hz, 32-bit slots, gain shift %d",
        BENCH_DUPLEX_SAMPLE_RATE,
        BENCH_MIC_GAIN_SHIFT
    );
    ESP_LOGW(TAG, "%s", BENCH_FEEDBACK_WARNING);

    esp_err_t err = bench_duplex_init(BENCH_DUPLEX_SAMPLE_RATE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "duplex init failed: %s", esp_err_to_name(err));
        ESP_LOGE(TAG, "check BCLK/WS/DIN/SD wiring, MAX98357A SD, and INMP441 power");
        vTaskDelete(NULL);
        return;
    }

    err = bench_oled_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "OLED unavailable: %s", esp_err_to_name(err));
    } else {
        char state[24];
        snprintf(state, sizeof(state), "GAIN SHIFT %d", BENCH_MIC_GAIN_SHIFT);
        bench_oled_set_status("LOOPBACK", state, 0);
    }

    static int16_t mono[BENCH_DUPLEX_CHUNK_FRAMES];
    int level = 0;
    int64_t next_log_us = 0;

    while (true) {
        size_t frames = 0;
        err = bench_duplex_read_mono(
            mono,
            BENCH_DUPLEX_CHUNK_FRAMES,
            &frames,
            BENCH_DUPLEX_READ_TIMEOUT_MS
        );
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "read failed: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        if (frames == 0) {
            continue;
        }

        int rms = compute_rms(mono, frames);
        int new_level = rms_to_percent(rms);
        level = (level * 3 + new_level) / 4;
        bench_oled_set_level(level);

        err = bench_duplex_write_mono(mono, frames);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "write failed: %s", esp_err_to_name(err));
        }

        int64_t now = esp_timer_get_time();
        if (now >= next_log_us) {
            ESP_LOGI(TAG, "level %d%% (RMS %d)", level, rms);
            next_log_us = now + 1000000;
        }
    }
}
