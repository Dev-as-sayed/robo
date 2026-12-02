#include "app_config.h"

#include <stdbool.h>

#include "app_state.h"
#include "audio_io.h"
#include "buttons.h"
#include "config_store.h"
#include "console.h"
#include "device_identity.h"
#include "display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led.h"
#include "ota.h"
#include "provisioning.h"
#include "reminders.h"
#include "time_sync.h"
#include "ui.h"
#include "voice.h"
#include "wifi_manager.h"
#include "ws_client.h"

static const char *TAG = "app";

static void restart_with_error(const char *step, esp_err_t err)
{
    ESP_LOGE(TAG, "%s failed: %s", step, esp_err_to_name(err));
    ui_show_error("Robo could not start", esp_err_to_name(err));
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_restart();
}

static void require_ok(const char *step, esp_err_t err)
{
    if (err != ESP_OK) {
        restart_with_error(step, err);
    }
}

#if !CONFIG_ROBO_SERIAL_TEST_MODE
static void time_retry_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(60000));
        if (!time_sync_is_valid() && wifi_manager_is_connected()) {
            time_sync_start();
        }
    }
}

static void wait_for_setup(void)
{
    int attempts = 0;
    while (true) {
        esp_err_t err = provisioning_ensure();
        if (err == ESP_OK) {
            return;
        }

        ESP_LOGE(TAG, "provisioning failed: %s", esp_err_to_name(err));
        ui_show_error("Setup needed", "Open Robo on your phone to pair this device");
        vTaskDelay(pdMS_TO_TICKS(10000));
        attempts++;
        if (attempts >= 3) {
            esp_restart();
        }
    }
}
#endif

void app_main(void)
{
    ESP_LOGI(TAG, "Robo starting on %s", CONFIG_IDF_TARGET);

    require_ok("config store", config_store_init());
    require_ok("device identity", device_identity_init());
    require_ok("app state", app_state_init());

    ESP_LOGI(TAG, "device %s firmware %s", device_identity_id(), device_identity_firmware_version());

    esp_err_t err = display_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "display unavailable: %s", esp_err_to_name(err));
    }

    err = ui_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "UI unavailable: %s", esp_err_to_name(err));
    }

#if CONFIG_ROBO_SERIAL_TEST_MODE
    ota_confirm_boot();

    app_state_set_phase(ROBO_PHASE_IDLE, "serial test");

    ESP_LOGW(TAG, "keep the microphone and speaker apart to avoid feedback");

    err = audio_io_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "audio unavailable: %s", esp_err_to_name(err));
        ui_show_error("Audio unavailable", "Check I2S wiring");
    } else {
        audio_io_play_tone(660, 120);
    }

    console_init();

    char message[ROBO_UI_TEXT_MAX];
    console_get_message(message, sizeof(message));
    if (message[0] != '\0') {
        ui_show_message("Robo", message);
    }

    ESP_LOGI(TAG, "serial test mode: type 'help' in the monitor");
    ESP_LOGI(TAG, "example: msg Hello from my ESP32");
    ESP_LOGI(TAG, "free heap %u bytes", (unsigned)esp_get_free_heap_size());
    vTaskDelete(NULL);
    return;
#else
    err = buttons_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "buttons unavailable: %s", esp_err_to_name(err));
    }

    err = led_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "status LED unavailable: %s", esp_err_to_name(err));
    }

    require_ok("OTA state", ota_init());
    require_ok("Wi-Fi", wifi_manager_init());

    wait_for_setup();

    err = wifi_manager_start();
    if (err != ESP_OK) {
        if (provisioning_is_active()) {
            provisioning_notify("error:wifi");
        }
        restart_with_error("Wi-Fi start", err);
    }

    if (wifi_manager_wait_connected(pdMS_TO_TICKS(30000)) != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi has not connected yet");
    }

    if (wifi_manager_is_connected()) {
        time_sync_start();
    }

    BaseType_t created = xTaskCreatePinnedToCore(
        time_retry_task,
        "time_retry",
        4096,
        NULL,
        2,
        NULL,
        0
    );
    if (created != pdPASS) {
        ESP_LOGW(TAG, "cannot start time retry task");
    }

    err = voice_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "voice unavailable: %s", esp_err_to_name(err));
        ui_show_error("Voice unavailable", "Check the microphone and speaker wiring");
    } else {
        audio_io_play_tone(660, 120);
    }

    console_init();

    err = reminders_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "reminders unavailable: %s", esp_err_to_name(err));
    }

    err = ws_client_start();
    if (err != ESP_OK) {
        restart_with_error("WebSocket client", err);
    }

    ota_request_check();

    ESP_LOGI(TAG, "services started, free heap %u bytes", (unsigned)esp_get_free_heap_size());
    vTaskDelete(NULL);
#endif
}
