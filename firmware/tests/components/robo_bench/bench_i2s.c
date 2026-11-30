#include "robo_bench.h"

#include <string.h>

#include "bench_config.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "bench_i2s";
static i2s_chan_handle_t s_tx;
static i2s_chan_handle_t s_rx;
static int32_t s_duplex_raw[BENCH_DUPLEX_CHUNK_FRAMES * 2];
static int32_t s_duplex_out[BENCH_DUPLEX_CHUNK_FRAMES * 2];

static void duplex_cleanup(void)
{
    if (s_rx != NULL) {
        i2s_channel_disable(s_rx);
        i2s_del_channel(s_rx);
        s_rx = NULL;
    }
    if (s_tx != NULL) {
        i2s_channel_disable(s_tx);
        i2s_del_channel(s_tx);
        s_tx = NULL;
    }
}

esp_err_t bench_speaker_init(uint32_t sample_rate_hz)
{
    if (s_tx != NULL) {
        return ESP_OK;
    }

    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel_config.auto_clear_after_cb = true;

    esp_err_t err = i2s_new_channel(&channel_config, &s_tx, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel(TX) failed: %s", esp_err_to_name(err));
        return err;
    }

    i2s_std_config_t tx_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)BENCH_I2S_BCLK_GPIO,
            .ws = (gpio_num_t)BENCH_I2S_WS_GPIO,
            .dout = (gpio_num_t)BENCH_I2S_DOUT_GPIO,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    err = i2s_channel_init_std_mode(s_tx, &tx_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "TX init failed: %s", esp_err_to_name(err));
        i2s_del_channel(s_tx);
        s_tx = NULL;
        return err;
    }

    err = i2s_channel_enable(s_tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "TX enable failed: %s", esp_err_to_name(err));
        i2s_del_channel(s_tx);
        s_tx = NULL;
        return err;
    }

    ESP_LOGI(
        TAG,
        "speaker ready: %lu Hz, 16-bit stereo, BCLK=%d WS=%d DIN=%d",
        (unsigned long)sample_rate_hz,
        BENCH_I2S_BCLK_GPIO,
        BENCH_I2S_WS_GPIO,
        BENCH_I2S_DOUT_GPIO
    );
    return ESP_OK;
}

esp_err_t bench_speaker_write_stereo(const int16_t *samples, size_t frames)
{
    if (s_tx == NULL || samples == NULL || frames == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t bytes = frames * 2 * sizeof(int16_t);
    size_t written = 0;
    esp_err_t err = i2s_channel_write(s_tx, samples, bytes, &written, pdMS_TO_TICKS(200));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "speaker write failed: %s", esp_err_to_name(err));
        return err;
    }

    if (written != bytes) {
        ESP_LOGW(TAG, "speaker short write: %u/%u bytes", (unsigned)written, (unsigned)bytes);
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

void bench_speaker_deinit(void)
{
    if (s_tx != NULL) {
        i2s_channel_disable(s_tx);
        i2s_del_channel(s_tx);
        s_tx = NULL;
    }
}

esp_err_t bench_duplex_init(uint32_t sample_rate_hz)
{
    if (s_tx != NULL || s_rx != NULL) {
        return ESP_OK;
    }

    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel_config.auto_clear_after_cb = true;

    esp_err_t err = i2s_new_channel(&channel_config, &s_tx, &s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel(TX+RX) failed: %s", esp_err_to_name(err));
        return err;
    }

    i2s_std_config_t tx_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)BENCH_I2S_BCLK_GPIO,
            .ws = (gpio_num_t)BENCH_I2S_WS_GPIO,
            .dout = (gpio_num_t)BENCH_I2S_DOUT_GPIO,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    i2s_std_config_t rx_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate_hz),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)BENCH_I2S_BCLK_GPIO,
            .ws = (gpio_num_t)BENCH_I2S_WS_GPIO,
            .dout = I2S_GPIO_UNUSED,
            .din = (gpio_num_t)BENCH_I2S_DIN_GPIO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    err = i2s_channel_init_std_mode(s_tx, &tx_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "duplex TX init failed: %s", esp_err_to_name(err));
        duplex_cleanup();
        return err;
    }

    err = i2s_channel_init_std_mode(s_rx, &rx_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "duplex RX init failed: %s", esp_err_to_name(err));
        duplex_cleanup();
        return err;
    }

    err = i2s_channel_enable(s_tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "duplex TX enable failed: %s", esp_err_to_name(err));
        duplex_cleanup();
        return err;
    }

    err = i2s_channel_enable(s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "duplex RX enable failed: %s", esp_err_to_name(err));
        duplex_cleanup();
        return err;
    }

    ESP_LOGI(
        TAG,
        "duplex ready: %lu Hz, 32-bit stereo, gain shift %d, BCLK=%d WS=%d DIN=%d SD=%d",
        (unsigned long)sample_rate_hz,
        BENCH_MIC_GAIN_SHIFT,
        BENCH_I2S_BCLK_GPIO,
        BENCH_I2S_WS_GPIO,
        BENCH_I2S_DOUT_GPIO,
        BENCH_I2S_DIN_GPIO
    );
    return ESP_OK;
}

esp_err_t bench_duplex_read_mono(
    int16_t *mono,
    size_t max_frames,
    size_t *frames_read,
    uint32_t timeout_ms
)
{
    if (frames_read != NULL) {
        *frames_read = 0;
    }

    if (s_rx == NULL || mono == NULL || max_frames == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if (max_frames > BENCH_DUPLEX_CHUNK_FRAMES) {
        max_frames = BENCH_DUPLEX_CHUNK_FRAMES;
    }

    size_t bytes_wanted = max_frames * 2 * sizeof(int32_t);
    size_t bytes_read = 0;
    esp_err_t err = i2s_channel_read(
        s_rx,
        s_duplex_raw,
        bytes_wanted,
        &bytes_read,
        pdMS_TO_TICKS(timeout_ms)
    );
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
        ESP_LOGE(TAG, "mic read failed: %s", esp_err_to_name(err));
        return err;
    }

    size_t raw_frames = (bytes_read / sizeof(int32_t)) / 2;
    for (size_t index = 0; index < raw_frames; index++) {
        int32_t value = s_duplex_raw[index * 2] >> BENCH_MIC_GAIN_SHIFT;
        if (value > INT16_MAX) {
            value = INT16_MAX;
        } else if (value < INT16_MIN) {
            value = INT16_MIN;
        }
        mono[index] = (int16_t)value;
    }

    if (frames_read != NULL) {
        *frames_read = raw_frames;
    }
    return ESP_OK;
}

esp_err_t bench_duplex_write_mono(const int16_t *mono, size_t frames)
{
    if (s_tx == NULL || mono == NULL || frames == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if (frames > BENCH_DUPLEX_CHUNK_FRAMES) {
        frames = BENCH_DUPLEX_CHUNK_FRAMES;
    }

    for (size_t index = 0; index < frames; index++) {
        int32_t value = (int32_t)mono[index] * 65536;
        s_duplex_out[index * 2] = value;
        s_duplex_out[index * 2 + 1] = value;
    }

    size_t bytes = frames * 2 * sizeof(int32_t);
    size_t written = 0;
    esp_err_t err = i2s_channel_write(s_tx, s_duplex_out, bytes, &written, pdMS_TO_TICKS(200));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "loopback write failed: %s", esp_err_to_name(err));
        return err;
    }

    if (written != bytes) {
        ESP_LOGW(TAG, "loopback short write: %u/%u bytes", (unsigned)written, (unsigned)bytes);
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

void bench_duplex_deinit(void)
{
    duplex_cleanup();
}
