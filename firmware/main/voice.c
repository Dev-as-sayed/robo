#include "voice.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "app_state.h"
#include "audio_io.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui.h"
#include "ws_client.h"

#if CONFIG_ROBO_ENABLE_WAKE_WORD
#include "esp_afe_config.h"
#include "esp_afe_sr_iface.h"
#include "model_path.h"
#endif

#define VOICE_FALLBACK_FRAME_SAMPLES 512

#if CONFIG_ROBO_ENABLE_WAKE_WORD
static const char *TAG = "voice";
#endif

static TaskHandle_t s_task;
static int16_t *s_feed_buffer;
static size_t s_feed_frames;
static size_t s_feed_channels;
static volatile bool s_streaming;
static volatile bool s_button_owns_turn;
static char s_turn_id[65];
static int64_t s_turn_started_ms;
static int64_t s_last_voice_ms;
#if CONFIG_ROBO_ENABLE_WAKE_WORD
static int64_t s_last_wake_ms;
#endif
static bool s_speech_detected;
static size_t s_streamed_bytes;

#if CONFIG_ROBO_ENABLE_WAKE_WORD
static const esp_afe_sr_iface_t *s_afe;
static esp_afe_sr_data_t *s_afe_data;
#endif

static void make_turn_id(char *out, size_t out_len)
{
    snprintf(
        out,
        out_len,
        "turn-%08x%08x",
        (unsigned)esp_random(),
        (unsigned)esp_random()
    );
}

static void finish_turn(bool send_end)
{
    if (!s_streaming) {
        return;
    }

    if (send_end && ws_client_is_ready()) {
        ws_client_send_audio_end(s_turn_id);
    }

    s_streaming = false;
    s_button_owns_turn = false;
    s_speech_detected = false;
    s_streamed_bytes = 0;
    app_state_end_turn();

    if (send_end) {
        app_state_set_phase(ROBO_PHASE_THINKING, "thinking");
    }
}

static bool start_turn(bool from_button)
{
    if (s_streaming || app_state_muted()) {
        return false;
    }

    if (!ws_client_is_ready()) {
        if (from_button) {
            ui_show_error("Offline", "Connect to Wi-Fi before talking");
        }
        return false;
    }

    make_turn_id(s_turn_id, sizeof(s_turn_id));
    if (!ws_client_send_audio_start(s_turn_id)) {
        ui_show_error("Connection lost", "Try again in a moment");
        return false;
    }

    audio_io_playback_stop();

    s_streaming = true;
    s_button_owns_turn = from_button;
    s_speech_detected = false;
    s_streamed_bytes = 0;
    s_turn_started_ms = esp_timer_get_time() / 1000;
    s_last_voice_ms = s_turn_started_ms;

    app_state_begin_turn(s_turn_id);
    app_state_set_phase(ROBO_PHASE_LISTENING, "listening");
    return true;
}

static int16_t sample_rms(const int16_t *samples, size_t count)
{
    if (samples == NULL || count == 0) {
        return 0;
    }

    uint64_t sum = 0;
    for (size_t index = 0; index < count; index++) {
        int32_t value = samples[index];
        sum += (uint64_t)(value * value);
    }

    float average = (float)sum / (float)count;
    return (int16_t)sqrtf(average);
}

static void process_capture(const int16_t *samples, size_t count)
{
    if (!s_streaming || samples == NULL || count == 0) {
        return;
    }

    int64_t now = esp_timer_get_time() / 1000;
    int16_t rms = sample_rms(samples, count);

    if (rms >= CONFIG_ROBO_AUDIO_VAD_THRESHOLD) {
        s_last_voice_ms = now;
        s_speech_detected = true;
    }

    if (!ws_client_send_audio((const uint8_t *)samples, count * sizeof(int16_t))) {
        finish_turn(false);
        return;
    }

    s_streamed_bytes += count * sizeof(int16_t);
    if (s_streamed_bytes >= ROBO_AUDIO_MAX_BYTES) {
        finish_turn(true);
        return;
    }

    int64_t elapsed = now - s_turn_started_ms;
    int64_t silence = now - s_last_voice_ms;

    if (s_speech_detected && silence >= CONFIG_ROBO_AUDIO_SILENCE_MS) {
        finish_turn(true);
        return;
    }

    if (!s_speech_detected && elapsed >= CONFIG_ROBO_AUDIO_NO_SPEECH_MS) {
        finish_turn(true);
        return;
    }

    if (elapsed >= CONFIG_ROBO_AUDIO_TURN_TIMEOUT_MS) {
        finish_turn(true);
    }
}

static void check_turn_timeout(void)
{
    if (!s_streaming) {
        return;
    }

    int64_t now = esp_timer_get_time() / 1000;
    int64_t elapsed = now - s_turn_started_ms;
    int64_t silence = now - s_last_voice_ms;

    if (s_speech_detected && silence >= CONFIG_ROBO_AUDIO_SILENCE_MS) {
        finish_turn(true);
    } else if (!s_speech_detected && elapsed >= CONFIG_ROBO_AUDIO_NO_SPEECH_MS) {
        finish_turn(true);
    } else if (elapsed >= CONFIG_ROBO_AUDIO_TURN_TIMEOUT_MS) {
        finish_turn(true);
    }
}

static void voice_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);

    while (true) {
        if (app_state_muted()) {
            vTaskDelay(pdMS_TO_TICKS(50));
            esp_task_wdt_reset();
            check_turn_timeout();
            continue;
        }

        size_t frames = audio_io_read_mic(
            s_feed_buffer,
            s_feed_frames,
            pdMS_TO_TICKS(100)
        );

        if (frames == 0) {
            check_turn_timeout();
            esp_task_wdt_reset();
            continue;
        }

        if (frames < s_feed_frames) {
            size_t offset = frames * s_feed_channels;
            size_t total = s_feed_frames * s_feed_channels;
            memset(s_feed_buffer + offset, 0, (total - offset) * sizeof(int16_t));
        }

#if CONFIG_ROBO_ENABLE_WAKE_WORD
        if (s_afe != NULL && s_afe_data != NULL) {
            int fed = s_afe->feed(s_afe_data, s_feed_buffer);
            if (fed < 0) {
                ESP_LOGW(TAG, "AFE feed failed");
            } else {
                afe_fetch_result_t *result = s_afe->fetch(s_afe_data);
                if (result != NULL && result->ret_value != ESP_FAIL) {
                    int64_t now = esp_timer_get_time() / 1000;
                    if (result->wakeup_state == WAKENET_DETECTED &&
                        now - s_last_wake_ms >= CONFIG_ROBO_WAKE_WORD_COOLDOWN_MS) {
                        s_last_wake_ms = now;
                        start_turn(false);
                    }

                    if (s_streaming && result->data != NULL && result->data_size > 0) {
                        process_capture(
                            (const int16_t *)result->data,
                            (size_t)result->data_size / sizeof(int16_t)
                        );
                    }
                }
            }
        } else if (s_streaming) {
            process_capture(s_feed_buffer, frames * s_feed_channels);
        }
#else
        if (s_streaming) {
            process_capture(s_feed_buffer, frames * s_feed_channels);
        }
#endif

        check_turn_timeout();
        esp_task_wdt_reset();
    }
}

static esp_err_t init_afe(void)
{
    s_feed_frames = VOICE_FALLBACK_FRAME_SAMPLES;
    s_feed_channels = CONFIG_ROBO_MIC_CHANNELS;

#if CONFIG_ROBO_ENABLE_WAKE_WORD
    char input_format[3] = {'M', '\0', '\0'};
    if (CONFIG_ROBO_MIC_CHANNELS > 1) {
        input_format[1] = 'M';
    }

    srmodel_list_t *models = esp_srmodel_init("model");
    if (models == NULL) {
        ESP_LOGW(TAG, "no ESP-SR model partition; wake word disabled");
    } else {
        afe_config_t *config = afe_config_init(
            input_format,
            models,
            AFE_TYPE_SR,
            AFE_MODE_LOW_COST
        );
        if (config == NULL) {
            ESP_LOGW(TAG, "AFE config init failed; wake word disabled");
        } else {
            config->aec_init = false;
            config->se_init = false;
            config->ns_init = false;
            config->vad_init = false;
            config->wakenet_init = true;

            s_afe = esp_afe_handle_from_config(config);
            if (s_afe != NULL) {
                s_afe_data = s_afe->create_from_config(config);
            }
            afe_config_free(config);
        }
    }

    if (s_afe == NULL || s_afe_data == NULL) {
        ESP_LOGW(TAG, "AFE init failed; using button-only capture");
        s_afe = NULL;
        s_afe_data = NULL;
    } else {
        int feed_frames = s_afe->get_feed_chunksize(s_afe_data);
        int feed_channels = s_afe->get_feed_channel_num(s_afe_data);
        if (feed_frames > 0) {
            s_feed_frames = (size_t)feed_frames;
        }
        if (feed_channels > 0) {
            s_feed_channels = (size_t)feed_channels;
        }
    }
#endif

    s_feed_buffer = heap_caps_malloc(
        s_feed_frames * s_feed_channels * sizeof(int16_t),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    if (s_feed_buffer == NULL) {
        s_feed_buffer = malloc(s_feed_frames * s_feed_channels * sizeof(int16_t));
    }

    return s_feed_buffer != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t voice_init(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }

    esp_err_t err = audio_io_init();
    if (err != ESP_OK) {
        return err;
    }

    err = init_afe();
    if (err != ESP_OK) {
        return err;
    }

    BaseType_t created = xTaskCreatePinnedToCore(
        voice_task,
        "voice",
        8192,
        NULL,
        10,
        &s_task,
        1
    );
    if (created != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void voice_button_pressed(void)
{
    if (s_task == NULL || app_state_muted() || s_streaming) {
        return;
    }

    start_turn(true);
}

void voice_button_released(void)
{
    if (s_button_owns_turn) {
        finish_turn(true);
    }
}

void voice_handle_state(const char *state, const char *turn_id)
{
    (void)turn_id;

    if (state == NULL) {
        return;
    }

    if (strcmp(state, "speaking") == 0) {
        finish_turn(false);
        return;
    }

    if (strcmp(state, "error") == 0) {
        finish_turn(false);
        audio_io_playback_stop();
        return;
    }

    if (strcmp(state, "idle") == 0 && s_streaming) {
        finish_turn(true);
    }
}

void voice_handle_tts_start(int sample_rate)
{
    (void)sample_rate;
}

void voice_handle_tts_audio(const uint8_t *data, size_t length)
{
    audio_io_playback_write(data, length);
}

void voice_handle_tts_end(void)
{
    audio_io_playback_end();
}

void voice_handle_disconnect(void)
{
    finish_turn(false);
    audio_io_playback_stop();
}

void voice_handle_mute(bool muted)
{
    if (muted) {
        finish_turn(true);
        audio_io_playback_stop();
    }
}
