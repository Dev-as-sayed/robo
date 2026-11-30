#include <math.h>
#include <stdint.h>

#include "bench_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "robo_bench.h"

#define TONE_LUT_SIZE 1024

static const char *TAG = "speaker_tone";

void app_main(void)
{
    ESP_LOGI(
        TAG,
        "tone test: %d Hz, 16-bit stereo, %d Hz",
        BENCH_TONE_HZ,
        BENCH_TONE_SAMPLE_RATE
    );
    ESP_LOGW(TAG, "%s", BENCH_FEEDBACK_WARNING);

    esp_err_t err = bench_speaker_init(BENCH_TONE_SAMPLE_RATE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "speaker init failed: %s", esp_err_to_name(err));
        ESP_LOGE(TAG, "check BCLK/WS/DIN wiring and MAX98357A power");
        vTaskDelete(NULL);
        return;
    }

    static int16_t lut[TONE_LUT_SIZE];
    for (int index = 0; index < TONE_LUT_SIZE; index++) {
        float phase = 2.0f * 3.14159265358979323846f * (float)index / (float)TONE_LUT_SIZE;
        lut[index] = (int16_t)(sinf(phase) * (float)BENCH_TONE_AMPLITUDE);
    }

    static int16_t stereo[BENCH_TONE_CHUNK_FRAMES * 2];
    uint32_t phase = 0;
    uint32_t step = (uint32_t)(
        ((double)BENCH_TONE_HZ * 4294967296.0) / (double)BENCH_TONE_SAMPLE_RATE
    );

    while (true) {
        for (int index = 0; index < BENCH_TONE_CHUNK_FRAMES; index++) {
            int16_t sample = lut[phase >> 22];
            stereo[index * 2] = sample;
            stereo[index * 2 + 1] = sample;
            phase += step;
        }

        err = bench_speaker_write_stereo(stereo, BENCH_TONE_CHUNK_FRAMES);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "tone write failed: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}
