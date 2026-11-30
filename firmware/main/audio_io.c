#include "audio_io.h"

#include <math.h>
#include <string.h>

#include "app_config.h"
#include "app_state.h"
#include "config_store.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define AUDIO_RING_CAPACITY ROBO_AUDIO_PLAYBACK_BUFFER_BYTES
#define PLAYBACK_CHUNK_BYTES 4096
#define MIC_RAW_FRAMES 2048
#define MIC_HW_CHANNELS 2
#define PLAYBACK_WRITE_SAMPLES 512

static const char *TAG = "audio_io";

typedef struct {
    uint8_t *buffer;
    size_t capacity;
    size_t head;
    size_t tail;
    size_t used;
    SemaphoreHandle_t lock;
} audio_ring_t;

static i2s_chan_handle_t s_tx;
static i2s_chan_handle_t s_rx;
static audio_ring_t s_ring;
static SemaphoreHandle_t s_tx_lock;
static TaskHandle_t s_playback_task;
static volatile bool s_playing;
static volatile bool s_input_ended;
static volatile int s_source_rate = ROBO_AUDIO_SAMPLE_RATE;
static volatile uint8_t s_volume = 70;
static int16_t s_last_sample;
static float s_position;
static bool s_have_last;
static int32_t s_mic_raw[MIC_RAW_FRAMES * MIC_HW_CHANNELS];
static int32_t s_playback_stereo[PLAYBACK_WRITE_SAMPLES * 2];
static int16_t *s_resample_buffer;
static size_t s_resample_capacity;

static void ring_flush(void)
{
    if (s_ring.lock == NULL) {
        return;
    }

    xSemaphoreTake(s_ring.lock, portMAX_DELAY);
    s_ring.head = 0;
    s_ring.tail = 0;
    s_ring.used = 0;
    xSemaphoreGive(s_ring.lock);
}

static void ring_push(const uint8_t *data, size_t length)
{
    if (s_ring.lock == NULL || data == NULL || length == 0) {
        return;
    }

    xSemaphoreTake(s_ring.lock, portMAX_DELAY);

    if (length > s_ring.capacity) {
        data += length - s_ring.capacity;
        length = s_ring.capacity;
    }

    while (s_ring.used + length > s_ring.capacity) {
        size_t drop = s_ring.used + length - s_ring.capacity;
        if (drop > s_ring.used) {
            drop = s_ring.used;
        }
        s_ring.tail = (s_ring.tail + drop) % s_ring.capacity;
        s_ring.used -= drop;
    }

    size_t first = s_ring.capacity - s_ring.head;
    if (first > length) {
        first = length;
    }

    memcpy(s_ring.buffer + s_ring.head, data, first);
    if (length > first) {
        memcpy(s_ring.buffer, data + first, length - first);
    }

    s_ring.head = (s_ring.head + length) % s_ring.capacity;
    s_ring.used += length;

    xSemaphoreGive(s_ring.lock);

    if (s_playback_task != NULL) {
        xTaskNotifyGive(s_playback_task);
    }
}

static size_t ring_pop(uint8_t *data, size_t max_length)
{
    if (s_ring.lock == NULL || data == NULL || max_length == 0) {
        return 0;
    }

    size_t copied = 0;
    xSemaphoreTake(s_ring.lock, portMAX_DELAY);

    if (s_ring.used > 0) {
        size_t amount = s_ring.used;
        if (amount > max_length) {
            amount = max_length;
        }

        size_t first = s_ring.capacity - s_ring.tail;
        if (first > amount) {
            first = amount;
        }

        memcpy(data, s_ring.buffer + s_ring.tail, first);
        if (amount > first) {
            memcpy(data + first, s_ring.buffer, amount - first);
        }

        s_ring.tail = (s_ring.tail + amount) % s_ring.capacity;
        s_ring.used -= amount;
        copied = amount;
    }

    xSemaphoreGive(s_ring.lock);
    return copied;
}

static void write_samples(const int16_t *samples, size_t count)
{
    if (s_tx == NULL || samples == NULL || count == 0) {
        return;
    }

    size_t offset = 0;
    while (offset < count) {
        size_t chunk = count - offset;
        if (chunk > PLAYBACK_WRITE_SAMPLES) {
            chunk = PLAYBACK_WRITE_SAMPLES;
        }

        for (size_t index = 0; index < chunk; index++) {
            int32_t value = (int32_t)samples[offset + index] * 65536;
            s_playback_stereo[index * 2] = value;
            s_playback_stereo[index * 2 + 1] = value;
        }

        size_t written = 0;
        esp_err_t err = i2s_channel_write(
            s_tx,
            s_playback_stereo,
            chunk * MIC_HW_CHANNELS * sizeof(int32_t),
            &written,
            pdMS_TO_TICKS(200)
        );
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "i2s write failed: %s", esp_err_to_name(err));
            return;
        }

        offset += chunk;
    }
}

static size_t resample(const int16_t *input, size_t count)
{
    if (s_resample_buffer == NULL || s_resample_capacity == 0) {
        return 0;
    }

    int source_rate = s_source_rate;
    if (source_rate <= 0) {
        source_rate = ROBO_AUDIO_SAMPLE_RATE;
    }

    uint8_t volume = s_volume;
    if (volume > 100) {
        volume = 100;
    }

    size_t output_count = 0;

    if (source_rate == ROBO_AUDIO_SAMPLE_RATE) {
        for (size_t index = 0; index < count && output_count < s_resample_capacity; index++) {
            int32_t value = (int32_t)input[index] * volume / 100;
            if (value > 32767) {
                value = 32767;
            } else if (value < -32768) {
                value = -32768;
            }
            s_resample_buffer[output_count++] = (int16_t)value;
        }
        return output_count;
    }

    const float step = (float)source_rate / (float)ROBO_AUDIO_SAMPLE_RATE;

    for (size_t index = 0; index < count; index++) {
        int16_t current = input[index];

        if (!s_have_last) {
            s_last_sample = current;
            s_have_last = true;
            s_position = 0.0f;
        }

        while (s_position < 1.0f && output_count < s_resample_capacity) {
            float mixed = (float)s_last_sample + ((float)current - (float)s_last_sample) * s_position;
            int32_t value = (int32_t)mixed * volume / 100;
            if (value > 32767) {
                value = 32767;
            } else if (value < -32768) {
                value = -32768;
            }
            s_resample_buffer[output_count++] = (int16_t)value;
            s_position += step;
        }

        s_position -= 1.0f;
        s_last_sample = current;
    }

    return output_count;
}

static void playback_task(void *arg)
{
    (void)arg;
    uint8_t *chunk = heap_caps_malloc(PLAYBACK_CHUNK_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (chunk == NULL) {
        chunk = malloc(PLAYBACK_CHUNK_BYTES);
    }

    if (chunk == NULL) {
        ESP_LOGE(TAG, "cannot allocate playback buffer");
        vTaskDelete(NULL);
        return;
    }

    while (true) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));

        if (!s_playing) {
            continue;
        }

        size_t received = ring_pop(chunk, PLAYBACK_CHUNK_BYTES);

        if (received > 0) {
            size_t sample_count = received / sizeof(int16_t);
            const int16_t *samples = (const int16_t *)chunk;

            xSemaphoreTake(s_tx_lock, portMAX_DELAY);
            if (s_playing) {
                size_t output = resample(samples, sample_count);
                write_samples(s_resample_buffer, output);
            }
            xSemaphoreGive(s_tx_lock);
            continue;
        }

        if (s_input_ended) {
            xSemaphoreTake(s_tx_lock, portMAX_DELAY);
            s_playing = false;
            s_input_ended = false;
            s_have_last = false;
            s_position = 0.0f;
            xSemaphoreGive(s_tx_lock);
        }
    }
}

static esp_err_t init_i2s(void)
{
    i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel_config.auto_clear_after_cb = true;

    esp_err_t err = i2s_new_channel(&channel_config, &s_tx, &s_rx);
    if (err != ESP_OK) {
        return err;
    }

    i2s_std_config_t tx_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(ROBO_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)CONFIG_ROBO_I2S_BCLK_GPIO,
            .ws = (gpio_num_t)CONFIG_ROBO_I2S_WS_GPIO,
            .dout = (gpio_num_t)CONFIG_ROBO_I2S_DOUT_GPIO,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    i2s_std_config_t rx_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(ROBO_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)CONFIG_ROBO_I2S_BCLK_GPIO,
            .ws = (gpio_num_t)CONFIG_ROBO_I2S_WS_GPIO,
            .dout = I2S_GPIO_UNUSED,
            .din = (gpio_num_t)CONFIG_ROBO_I2S_DIN_GPIO,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    err = i2s_channel_init_std_mode(s_tx, &tx_config);
    if (err != ESP_OK) {
        return err;
    }

    err = i2s_channel_init_std_mode(s_rx, &rx_config);
    if (err != ESP_OK) {
        return err;
    }

    err = i2s_channel_enable(s_tx);
    if (err != ESP_OK) {
        return err;
    }

    return i2s_channel_enable(s_rx);
}

esp_err_t audio_io_init(void)
{
    s_tx_lock = xSemaphoreCreateMutex();
    s_ring.lock = xSemaphoreCreateMutex();
    if (s_tx_lock == NULL || s_ring.lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_ring.capacity = AUDIO_RING_CAPACITY;
    s_ring.buffer = heap_caps_malloc(s_ring.capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_ring.buffer == NULL) {
        s_ring.buffer = malloc(s_ring.capacity);
    }
    if (s_ring.buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    s_resample_capacity = (PLAYBACK_CHUNK_BYTES / sizeof(int16_t)) * 3;
    s_resample_buffer = heap_caps_malloc(
        s_resample_capacity * sizeof(int16_t),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    if (s_resample_buffer == NULL) {
        s_resample_buffer = malloc(s_resample_capacity * sizeof(int16_t));
    }
    if (s_resample_buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    uint8_t volume = 70;
    if (config_store_get_u8("volume", &volume) == ESP_OK && volume <= 100) {
        s_volume = volume;
    }

#if CONFIG_ROBO_SPK_ENABLE_GPIO >= 0
    gpio_config_t enable_config = {
        .pin_bit_mask = 1ULL << CONFIG_ROBO_SPK_ENABLE_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&enable_config);
    gpio_set_level((gpio_num_t)CONFIG_ROBO_SPK_ENABLE_GPIO, 1);
#endif

    esp_err_t err = init_i2s();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S init failed: %s", esp_err_to_name(err));
        return err;
    }

    BaseType_t created = xTaskCreatePinnedToCore(
        playback_task,
        "audio_out",
        6144,
        NULL,
        9,
        &s_playback_task,
        1
    );
    if (created != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

size_t audio_io_read_mic(int16_t *frames, size_t frame_count, TickType_t timeout)
{
    if (s_rx == NULL || frames == NULL || frame_count == 0) {
        return 0;
    }

    if (frame_count > MIC_RAW_FRAMES) {
        frame_count = MIC_RAW_FRAMES;
    }

    const size_t channels = CONFIG_ROBO_MIC_CHANNELS;
    size_t bytes_wanted = frame_count * MIC_HW_CHANNELS * sizeof(int32_t);
    size_t bytes_read = 0;

    esp_err_t err = i2s_channel_read(s_rx, s_mic_raw, bytes_wanted, &bytes_read, timeout);
    if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
        return 0;
    }

    size_t raw_frames = (bytes_read / sizeof(int32_t)) / MIC_HW_CHANNELS;

    for (size_t index = 0; index < raw_frames; index++) {
        if (channels == 1) {
            frames[index] = (int16_t)(s_mic_raw[index * MIC_HW_CHANNELS] >> 16);
        } else {
            frames[index * 2] = (int16_t)(s_mic_raw[index * MIC_HW_CHANNELS] >> 16);
            frames[index * 2 + 1] = (int16_t)(s_mic_raw[index * MIC_HW_CHANNELS + 1] >> 16);
        }
    }

    return raw_frames;
}

bool audio_io_playback_start(int sample_rate)
{
    if (s_tx == NULL || s_playback_task == NULL || app_state_muted()) {
        return false;
    }

    if (sample_rate <= 0) {
        sample_rate = ROBO_AUDIO_SAMPLE_RATE;
    }

    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    s_source_rate = sample_rate;
    s_last_sample = 0;
    s_position = 0.0f;
    s_have_last = false;
    s_input_ended = false;
    s_playing = true;
    xSemaphoreGive(s_tx_lock);

    ring_flush();
    return true;
}

size_t audio_io_playback_write(const uint8_t *data, size_t length)
{
    if (!s_playing || data == NULL || length == 0) {
        return 0;
    }

    ring_push(data, length);
    return length;
}

void audio_io_playback_end(void)
{
    s_input_ended = true;
    if (s_playback_task != NULL) {
        xTaskNotifyGive(s_playback_task);
    }
}

void audio_io_playback_stop(void)
{
    s_playing = false;
    s_input_ended = false;

    if (s_tx_lock != NULL) {
        xSemaphoreTake(s_tx_lock, portMAX_DELAY);
        s_have_last = false;
        s_position = 0.0f;
        xSemaphoreGive(s_tx_lock);
    }

    ring_flush();
}

bool audio_io_playback_active(void)
{
    return s_playing;
}

esp_err_t audio_io_play_tone(uint32_t frequency_hz, uint32_t duration_ms)
{
    if (s_tx == NULL || s_tx_lock == NULL || duration_ms == 0 || app_state_muted()) {
        return ESP_ERR_INVALID_STATE;
    }

    audio_io_playback_stop();

    const int sample_rate = ROBO_AUDIO_SAMPLE_RATE;
    const size_t total_samples = (size_t)((uint64_t)sample_rate * duration_ms / 1000);
    int16_t buffer[256];
    size_t written_total = 0;
    size_t phase_samples = 0;

    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    while (written_total < total_samples) {
        size_t count = total_samples - written_total;
        if (count > sizeof(buffer) / sizeof(buffer[0])) {
            count = sizeof(buffer) / sizeof(buffer[0]);
        }

        for (size_t index = 0; index < count; index++) {
            float phase = 2.0f * 3.14159265358979323846f * (float)frequency_hz *
                          (float)(phase_samples + index) / (float)sample_rate;
            buffer[index] = (int16_t)(sinf(phase) * 9000.0f);
        }

        write_samples(buffer, count);

        phase_samples += count;
        written_total += count;
    }
    xSemaphoreGive(s_tx_lock);

    return ESP_OK;
}

void audio_io_set_volume(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }

    s_volume = percent;
    config_store_set_u8("volume", percent);
}

uint8_t audio_io_get_volume(void)
{
    return s_volume;
}
