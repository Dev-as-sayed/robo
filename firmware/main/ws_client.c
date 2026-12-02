#include "ws_client.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "app_state.h"
#include "audio_io.h"
#include "config_store.h"
#include "device_identity.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "ota.h"
#include "protocol.h"
#include "provisioning.h"
#include "reminders.h"
#include "ui.h"
#include "time_sync.h"
#include "voice.h"
#include "wifi_manager.h"

#if CONFIG_ROBO_BATTERY_ADC_CHANNEL >= 0
#include "esp_adc/adc_oneshot.h"
#endif

#define WS_CONNECTED_BIT BIT0
#define WS_AUTHENTICATED_BIT BIT1
#define WS_DISCONNECTED_BIT BIT2
#define WS_AUTH_FAILED_BIT BIT3
#define WS_TEXT_BUFFER_SIZE 8192

static const char *TAG = "ws";
static esp_websocket_client_handle_t s_client;
static EventGroupHandle_t s_events;
static SemaphoreHandle_t s_send_lock;
static TaskHandle_t s_task;
static volatile bool s_ready;
static char s_uri[ROBO_URL_MAX + 32];
static int s_auth_failures;
static robo_server_message_t s_message;
static char s_text_buffer[WS_TEXT_BUFFER_SIZE + 1];
static size_t s_text_length;
static bool s_incoming_binary;

#if CONFIG_ROBO_BATTERY_ADC_CHANNEL >= 0
static adc_oneshot_unit_handle_t s_adc;
static bool s_adc_ready;
#endif

static void build_uri(void)
{
    char base[ROBO_URL_MAX];
    config_store_get_server_url(base, sizeof(base));

    size_t length = strlen(base);
    while (length > 0 && base[length - 1] == '/') {
        base[length - 1] = '\0';
        length--;
    }

    if (strstr(base, ROBO_WS_PATH) == NULL) {
        snprintf(s_uri, sizeof(s_uri), "%s%s", base, ROBO_WS_PATH);
    } else {
        strlcpy(s_uri, base, sizeof(s_uri));
    }
}

static int read_battery_percent(void)
{
#if CONFIG_ROBO_BATTERY_ADC_CHANNEL >= 0
    if (!s_adc_ready) {
        adc_oneshot_unit_init_cfg_t unit_config = {
            .unit_id = ADC_UNIT_1,
        };
        if (adc_oneshot_new_unit(&unit_config, &s_adc) != ESP_OK) {
            return -1;
        }

        adc_oneshot_chan_cfg_t channel_config = {
            .atten = ADC_ATTEN_DB_12,
            .bitwidth = ADC_BITWIDTH_DEFAULT,
        };
        if (adc_oneshot_config_channel(
                s_adc,
                (adc_channel_t)CONFIG_ROBO_BATTERY_ADC_CHANNEL,
                &channel_config
            ) != ESP_OK) {
            adc_oneshot_del_unit(s_adc);
            s_adc = NULL;
            return -1;
        }

        s_adc_ready = true;
    }

    int raw = 0;
    if (adc_oneshot_read(s_adc, (adc_channel_t)CONFIG_ROBO_BATTERY_ADC_CHANNEL, &raw) != ESP_OK) {
        return -1;
    }

    float voltage = (float)raw / 4095.0f * 3.3f * ((float)CONFIG_ROBO_BATTERY_ADC_DIVIDER / 10.0f);
    float percent = (voltage - 3.3f) / (4.2f - 3.3f) * 100.0f;
    if (percent < 0.0f) {
        percent = 0.0f;
    }
    if (percent > 100.0f) {
        percent = 100.0f;
    }

    return (int)percent;
#else
    return -1;
#endif
}

static bool send_raw(const char *text, size_t length, bool require_ready)
{
    if (s_send_lock == NULL || text == NULL || length == 0) {
        return false;
    }

    bool sent = false;
    xSemaphoreTake(s_send_lock, portMAX_DELAY);
    if (s_client != NULL && (!require_ready || s_ready)) {
        int result = esp_websocket_client_send_text(
            s_client,
            text,
            (int)length,
            pdMS_TO_TICKS(2000)
        );
        sent = result >= 0;
    }
    xSemaphoreGive(s_send_lock);
    return sent;
}

static bool send_text(const char *text, size_t length)
{
    return send_raw(text, length, true);
}

static void send_status(void)
{
    char payload[256];
    int64_t uptime_ms = esp_timer_get_time() / 1000;
    size_t length = robo_protocol_build_status(
        payload,
        sizeof(payload),
        wifi_manager_get_rssi(),
        uptime_ms,
        read_battery_percent()
    );
    if (length > 0) {
        send_text(payload, length);
    }
}

static void handle_auth_error(const char *code, const char *message)
{
    provisioning_auth_failed();

    if (strcmp(code, "DEVICE_REVOKED") == 0) {
        ESP_LOGW(TAG, "device revoked");
        ui_show_error("Device revoked", "Pair this device again");
        config_store_set_token("");
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }

    s_auth_failures++;
    if (strcmp(code, "DEVICE_UNAUTHORIZED") == 0 && s_auth_failures >= 3) {
        ESP_LOGW(TAG, "device token rejected repeatedly");
        config_store_set_token("");
        vTaskDelay(pdMS_TO_TICKS(1500));
        esp_restart();
    }

    xEventGroupSetBits(s_events, WS_AUTH_FAILED_BIT);
    if (message != NULL && message[0] != '\0') {
        ui_show_error(code, message);
    }
}

static void handle_server_message(const robo_server_message_t *message);

static void handle_state(const robo_server_message_t *message)
{
    bool was_ready = s_ready;
    s_ready = true;
    app_state_set_ws_connected(true);
    app_state_set_authenticated(true);
    xEventGroupSetBits(s_events, WS_AUTHENTICATED_BIT);

    robo_phase_t phase = app_state_phase();
    if (strcmp(message->state, "idle") == 0) {
        phase = ROBO_PHASE_IDLE;
    } else if (strcmp(message->state, "listening") == 0) {
        phase = ROBO_PHASE_LISTENING;
    } else if (strcmp(message->state, "thinking") == 0) {
        phase = ROBO_PHASE_THINKING;
    } else if (strcmp(message->state, "speaking") == 0) {
        phase = ROBO_PHASE_SPEAKING;
    } else if (strcmp(message->state, "error") == 0) {
        phase = ROBO_PHASE_ERROR;
    }

    voice_handle_state(message->state, message->turn_id);
    app_state_set_phase(phase, message->state);

    if (strcmp(message->state, "listening") == 0 || strcmp(message->state, "error") == 0) {
        audio_io_playback_stop();
    }

    if (!was_ready) {
        s_auth_failures = 0;
        ota_confirm_boot();
        send_status();
        provisioning_ws_ready();
    }
}

static void handle_server_message(const robo_server_message_t *message)
{
    switch (message->type) {
        case ROBO_SERVER_MESSAGE_STATE:
            handle_state(message);
            break;

        case ROBO_SERVER_MESSAGE_TRANSCRIPT:
            ui_set_transcript(message->text);
            break;

        case ROBO_SERVER_MESSAGE_TTS_START:
            if (strcmp(message->codec, "pcm16") != 0) {
                ESP_LOGW(TAG, "unsupported TTS codec: %s", message->codec);
                audio_io_playback_stop();
                break;
            }
            if (message->sample_rate > 0) {
                audio_io_playback_start(message->sample_rate);
            }
            voice_handle_tts_start(message->sample_rate);
            break;

        case ROBO_SERVER_MESSAGE_TTS_END:
            audio_io_playback_end();
            voice_handle_tts_end();
            break;

        case ROBO_SERVER_MESSAGE_ERROR:
            if (strcmp(message->code, "DEVICE_UNAUTHORIZED") == 0 ||
                strcmp(message->code, "DEVICE_REVOKED") == 0 ||
                strcmp(message->code, "PROTOCOL_VERSION_UNSUPPORTED") == 0) {
                handle_auth_error(message->code, message->message);
            } else {
                audio_io_playback_stop();
                voice_handle_state("error", message->turn_id);
                ui_show_error(message->code, message->message);
            }
            break;

        case ROBO_SERVER_MESSAGE_REMINDER_FIRE:
            reminders_on_fire(message);
            break;

        case ROBO_SERVER_MESSAGE_REMINDER_SYNC:
            reminders_replace(message->reminders, message->reminder_count);
            break;

        case ROBO_SERVER_MESSAGE_TIMER_START:
            reminders_start_timer(
                message->timer_id,
                message->duration_seconds,
                message->timer_label
            );
            break;

        case ROBO_SERVER_MESSAGE_CLASS_ALERT:
            ui_show_class_alert(message);
            break;

        case ROBO_SERVER_MESSAGE_DISPLAY:
            ui_show_display(message);
            break;

        case ROBO_SERVER_MESSAGE_SPEAK:
            ui_set_transcript(message->text);
            break;

        case ROBO_SERVER_MESSAGE_OTA_AVAILABLE:
            ota_handle_available(&message->ota);
            break;

        case ROBO_SERVER_MESSAGE_UNKNOWN:
            break;
    }
}

static void handle_text_frame(const uint8_t *data, size_t length)
{
    if (length > WS_TEXT_BUFFER_SIZE) {
        ESP_LOGW(TAG, "text frame too large: %u", (unsigned)length);
        return;
    }

    memcpy(s_text_buffer, data, length);
    s_text_buffer[length] = '\0';

    if (robo_protocol_parse(s_text_buffer, length, &s_message) == ESP_OK) {
        handle_server_message(&s_message);
    } else {
        ESP_LOGW(TAG, "invalid server message");
    }
}

static void websocket_event_handler(
    void *handler_args,
    esp_event_base_t base,
    int32_t event_id,
    void *event_data
)
{
    (void)handler_args;
    (void)base;

    esp_websocket_event_data_t *data = event_data;

    if (event_id == WEBSOCKET_EVENT_CONNECTED) {
        xEventGroupSetBits(s_events, WS_CONNECTED_BIT);
        app_state_set_phase(ROBO_PHASE_CONNECTING, "Authenticating");

        char token[ROBO_TOKEN_MAX + 1];
        char locale[16];
        char payload[1024];

        if (!config_store_get_token(token, sizeof(token))) {
            xEventGroupSetBits(s_events, WS_AUTH_FAILED_BIT);
            return;
        }

        config_store_get_locale(locale, sizeof(locale));
        size_t length = robo_protocol_build_hello(
            payload,
            sizeof(payload),
            device_identity_id(),
            token,
            device_identity_firmware_version(),
            locale
        );

        memset(token, 0, sizeof(token));
        if (length == 0 || !send_raw(payload, length, false)) {
            xEventGroupSetBits(s_events, WS_AUTH_FAILED_BIT);
        }
        return;
    }

    if (event_id == WEBSOCKET_EVENT_DISCONNECTED) {
        s_ready = false;
        app_state_set_ws_connected(false);
        app_state_set_authenticated(false);
        audio_io_playback_stop();
        voice_handle_disconnect();
        xEventGroupSetBits(s_events, WS_DISCONNECTED_BIT);

        if (app_state_phase() != ROBO_PHASE_PROVISIONING) {
            app_state_set_phase(ROBO_PHASE_OFFLINE, "connection lost");
        }
        return;
    }

    if (event_id == WEBSOCKET_EVENT_ERROR) {
        ESP_LOGW(TAG, "websocket error");
        return;
    }

    if (event_id != WEBSOCKET_EVENT_DATA || data == NULL) {
        return;
    }

    int opcode = data->op_code & 0x0F;
    if (opcode == 0x02) {
        s_incoming_binary = true;
    } else if (opcode == 0x01) {
        s_incoming_binary = false;
        s_text_length = 0;
    } else if (opcode != 0x00) {
        return;
    }

    if (s_incoming_binary) {
        if (s_ready && data->data_len > 0) {
            audio_io_playback_write((const uint8_t *)data->data_ptr, (size_t)data->data_len);
        }
        return;
    }

    if (data->data_len <= 0) {
        return;
    }

    if (s_text_length + (size_t)data->data_len > WS_TEXT_BUFFER_SIZE) {
        s_text_length = 0;
        ESP_LOGW(TAG, "text message too large");
        return;
    }

    memcpy(s_text_buffer + s_text_length, data->data_ptr, (size_t)data->data_len);
    s_text_length += (size_t)data->data_len;

    bool complete = data->payload_len <= 0 ||
                    data->payload_offset + data->data_len >= data->payload_len;
    if (complete) {
        handle_text_frame((const uint8_t *)s_text_buffer, s_text_length);
        s_text_length = 0;
    }
}

static void destroy_client(void)
{
    esp_websocket_client_handle_t client = NULL;

    if (s_send_lock != NULL) {
        xSemaphoreTake(s_send_lock, portMAX_DELAY);
        client = s_client;
        s_client = NULL;
        s_ready = false;
        xSemaphoreGive(s_send_lock);
    } else {
        client = s_client;
        s_client = NULL;
        s_ready = false;
    }

    if (client != NULL) {
        esp_websocket_client_stop(client);
        esp_websocket_client_destroy(client);
    }
}

static void connected_loop(void)
{
    int64_t last_heartbeat = esp_timer_get_time() / 1000;
    int64_t last_status = last_heartbeat;

    while (s_ready && s_client != NULL) {
        EventBits_t bits = xEventGroupWaitBits(
            s_events,
            WS_DISCONNECTED_BIT | WS_AUTH_FAILED_BIT,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(1000)
        );

        if ((bits & (WS_DISCONNECTED_BIT | WS_AUTH_FAILED_BIT)) != 0) {
            break;
        }

        if (!wifi_manager_is_connected() || !esp_websocket_client_is_connected(s_client)) {
            break;
        }

        int64_t now = esp_timer_get_time() / 1000;
        if (now - last_heartbeat >= 25000) {
            char payload[64];
            size_t length = robo_protocol_build_heartbeat(payload, sizeof(payload));
            if (length > 0) {
                send_text(payload, length);
            }
            last_heartbeat = now;
        }

        if (now - last_status >= ROBO_STATUS_INTERVAL_MS) {
            send_status();
            last_status = now;
        }
    }
}

static void ws_supervisor_task(void *arg)
{
    (void)arg;
    uint32_t backoff_ms = ROBO_RECONNECT_MIN_MS;

    while (true) {
        if (!wifi_manager_is_connected()) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (!time_sync_is_valid()) {
            time_sync_start();
        }

        build_uri();
        if (s_uri[0] == '\0') {
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        xEventGroupClearBits(
            s_events,
            WS_CONNECTED_BIT | WS_AUTHENTICATED_BIT | WS_DISCONNECTED_BIT | WS_AUTH_FAILED_BIT
        );

        esp_websocket_client_config_t config = {
            .uri = s_uri,
            .disable_auto_reconnect = true,
            .network_timeout_ms = 10000,
            .task_stack = 12288,
            .task_prio = 5,
            .buffer_size = WS_TEXT_BUFFER_SIZE,
        };

        if (strncmp(s_uri, "wss://", 6) == 0) {
            config.crt_bundle_attach = esp_crt_bundle_attach;
        }

        s_client = esp_websocket_client_init(&config);
        if (s_client == NULL) {
            ESP_LOGE(TAG, "websocket init failed");
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
            backoff_ms *= 2;
            if (backoff_ms > ROBO_RECONNECT_MAX_MS) {
                backoff_ms = ROBO_RECONNECT_MAX_MS;
            }
            continue;
        }

        esp_websocket_register_events(
            s_client,
            WEBSOCKET_EVENT_ANY,
            websocket_event_handler,
            NULL
        );

        app_state_set_phase(ROBO_PHASE_CONNECTING, "Connecting to Robo");
        esp_err_t err = esp_websocket_client_start(s_client);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "websocket start failed: %s", esp_err_to_name(err));
            destroy_client();
            vTaskDelay(pdMS_TO_TICKS(backoff_ms));
            backoff_ms *= 2;
            if (backoff_ms > ROBO_RECONNECT_MAX_MS) {
                backoff_ms = ROBO_RECONNECT_MAX_MS;
            }
            continue;
        }

        EventBits_t bits = xEventGroupWaitBits(
            s_events,
            WS_AUTHENTICATED_BIT | WS_AUTH_FAILED_BIT | WS_DISCONNECTED_BIT,
            pdTRUE,
            pdFALSE,
            pdMS_TO_TICKS(ROBO_HELLO_TIMEOUT_MS + 5000)
        );

        if ((bits & WS_AUTHENTICATED_BIT) != 0) {
            s_auth_failures = 0;
            backoff_ms = ROBO_RECONNECT_MIN_MS;
            connected_loop();
        } else if ((bits & WS_AUTH_FAILED_BIT) != 0) {
            ESP_LOGW(TAG, "authenticated connection rejected");
        } else {
            ESP_LOGW(TAG, "websocket authentication timed out");
        }

        destroy_client();
        if (app_state_phase() != ROBO_PHASE_PROVISIONING) {
            app_state_set_phase(ROBO_PHASE_OFFLINE, "reconnecting");
        }

        uint32_t jitter = esp_random() % 500;
        vTaskDelay(pdMS_TO_TICKS(backoff_ms + jitter));
        backoff_ms *= 2;
        if (backoff_ms > ROBO_RECONNECT_MAX_MS) {
            backoff_ms = ROBO_RECONNECT_MAX_MS;
        }
    }
}

esp_err_t ws_client_start(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }

    s_events = xEventGroupCreate();
    s_send_lock = xSemaphoreCreateMutex();
    if (s_events == NULL || s_send_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    BaseType_t created = xTaskCreatePinnedToCore(
        ws_supervisor_task,
        "robo_ws",
        12288,
        NULL,
        5,
        &s_task,
        0
    );
    if (created != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

bool ws_client_is_ready(void)
{
    return s_ready && s_client != NULL;
}

bool ws_client_send_text(const char *text, size_t length)
{
    return send_text(text, length);
}

bool ws_client_send_audio(const uint8_t *data, size_t length)
{
    if (s_send_lock == NULL || data == NULL || length == 0) {
        return false;
    }

    bool sent = false;
    xSemaphoreTake(s_send_lock, portMAX_DELAY);
    if (s_ready && s_client != NULL) {
        int result = esp_websocket_client_send_bin(
            s_client,
            (const char *)data,
            (int)length,
            pdMS_TO_TICKS(1000)
        );
        sent = result >= 0;
    }
    xSemaphoreGive(s_send_lock);
    return sent;
}

bool ws_client_send_audio_start(const char *turn_id)
{
    char payload[256];
    size_t length = robo_protocol_build_audio_start(
        payload,
        sizeof(payload),
        turn_id,
        "pcm16",
        ROBO_AUDIO_SAMPLE_RATE
    );
    return length > 0 && send_text(payload, length);
}

bool ws_client_send_audio_end(const char *turn_id)
{
    char payload[192];
    size_t length = robo_protocol_build_audio_end(payload, sizeof(payload), turn_id);
    return length > 0 && send_text(payload, length);
}

bool ws_client_send_button(const char *name, bool pressed)
{
    char payload[96];
    size_t length = robo_protocol_build_button(
        payload,
        sizeof(payload),
        name,
        pressed ? "pressed" : "released"
    );
    return length > 0 && send_text(payload, length);
}
