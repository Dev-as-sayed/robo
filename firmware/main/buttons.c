#include "buttons.h"

#include "app_config.h"
#include "app_state.h"
#include "audio_io.h"
#include "config_store.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "reminders.h"
#include "ui.h"
#include "voice.h"
#include "ws_client.h"

#define BUTTON_POLL_MS 10
#define BUTTON_DEBOUNCE_MS 30

static const char *TAG = "buttons";

typedef struct {
    gpio_num_t pin;
    bool pressed;
    bool stable_pressed;
    int64_t changed_at_ms;
} button_state_t;

static button_state_t s_talk = {.pin = CONFIG_ROBO_BTN_TALK_GPIO};
static button_state_t s_study = {.pin = CONFIG_ROBO_BTN_STUDY_GPIO};
static button_state_t s_mute = {.pin = CONFIG_ROBO_BTN_MUTE_GPIO};
static button_state_t s_volume_up = {.pin = CONFIG_ROBO_BTN_VOLUME_UP_GPIO};
static button_state_t s_volume_down = {.pin = CONFIG_ROBO_BTN_VOLUME_DOWN_GPIO};
static button_state_t s_reset = {.pin = CONFIG_ROBO_BTN_FACTORY_RESET_GPIO};
static bool s_muted;

static bool configure_button(gpio_num_t pin)
{
    if (pin < 0) {
        return false;
    }

    gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    return gpio_config(&config) == ESP_OK;
}

static bool raw_pressed(gpio_num_t pin)
{
    if (pin < 0) {
        return false;
    }

    return gpio_get_level(pin) == 0;
}

static bool debounce(button_state_t *button, int64_t now_ms)
{
    if (button->pin < 0) {
        return false;
    }

    bool current = raw_pressed(button->pin);
    if (current != button->pressed) {
        button->pressed = current;
        button->changed_at_ms = now_ms;
    }

    if (button->pressed != button->stable_pressed &&
        now_ms - button->changed_at_ms >= BUTTON_DEBOUNCE_MS) {
        button->stable_pressed = button->pressed;
        return true;
    }

    return false;
}

static void factory_reset(void)
{
    ESP_LOGW(TAG, "factory reset requested");
    app_state_set_phase(ROBO_PHASE_BOOT, "Factory reset");
    ui_show_error("Resetting Robo", "Wi-Fi and pairing data are being removed");
    audio_io_play_tone(440, 250);
    vTaskDelay(pdMS_TO_TICKS(250));
    audio_io_play_tone(330, 350);
    config_store_factory_reset();
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
}

static void send_button(const char *name, bool pressed)
{
    ws_client_send_button(name, pressed);
}

static void handle_talk(bool pressed)
{
    send_button("talk", pressed);
    if (pressed) {
        if (reminders_alarm_active()) {
            reminders_acknowledge();
            return;
        }
        voice_button_pressed();
    } else {
        voice_button_released();
    }
}

static void handle_study(bool pressed)
{
    send_button("study", pressed);
    if (!pressed) {
        return;
    }

    if (reminders_alarm_active()) {
        reminders_acknowledge();
        return;
    }

    reminders_toggle_study();
}

static void handle_mute(bool pressed)
{
    if (s_muted == pressed) {
        return;
    }

    s_muted = pressed;
    app_state_set_muted(pressed);
    voice_handle_mute(pressed);
    send_button("mute", pressed);
}

static void handle_volume(bool up)
{
    uint8_t volume = audio_io_get_volume();
    if (up) {
        volume = volume >= 90 ? 100 : (uint8_t)(volume + 10);
    } else {
        volume = volume <= 10 ? 0 : (uint8_t)(volume - 10);
    }
    audio_io_set_volume(volume);
}

static void buttons_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);
    int64_t combo_started_ms = 0;

    while (true) {
        int64_t now_ms = esp_timer_get_time() / 1000;

        if (debounce(&s_talk, now_ms)) {
            handle_talk(s_talk.stable_pressed);
        }

        if (debounce(&s_study, now_ms)) {
            handle_study(s_study.stable_pressed);
        }

        if (debounce(&s_mute, now_ms)) {
            handle_mute(s_mute.stable_pressed);
        }

        if (debounce(&s_volume_up, now_ms) && s_volume_up.stable_pressed) {
            handle_volume(true);
        }

        if (debounce(&s_volume_down, now_ms) && s_volume_down.stable_pressed) {
            handle_volume(false);
        }

        if (s_reset.pin >= 0) {
            debounce(&s_reset, now_ms);
            if (s_reset.stable_pressed &&
                now_ms - s_reset.changed_at_ms >= CONFIG_ROBO_FACTORY_RESET_HOLD_MS) {
                factory_reset();
            }
        } else if (s_talk.stable_pressed && s_study.stable_pressed) {
            if (combo_started_ms == 0) {
                combo_started_ms = now_ms;
            } else if (now_ms - combo_started_ms >= CONFIG_ROBO_FACTORY_RESET_HOLD_MS) {
                factory_reset();
            }
        } else {
            combo_started_ms = 0;
        }

        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}

esp_err_t buttons_init(void)
{
    configure_button(s_talk.pin);
    configure_button(s_study.pin);
    configure_button(s_mute.pin);
    configure_button(s_volume_up.pin);
    configure_button(s_volume_down.pin);
    configure_button(s_reset.pin);

    s_muted = raw_pressed(s_mute.pin);
    app_state_set_muted(s_muted);

    BaseType_t created = xTaskCreatePinnedToCore(
        buttons_task,
        "buttons",
        4096,
        NULL,
        5,
        NULL,
        0
    );

    return created == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
