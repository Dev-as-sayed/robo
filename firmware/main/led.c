#include "led.h"

#include <stdbool.h>

#include "app_config.h"
#include "app_state.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"
#include "reminders.h"

#if CONFIG_ROBO_LED_STRIP_GPIO >= 0
static const char *TAG = "led";
static led_strip_handle_t s_strip;
static bool s_ready;

static void apply_color(uint8_t red, uint8_t green, uint8_t blue)
{
    if (!s_ready || s_strip == NULL) {
        return;
    }

    led_strip_set_pixel(s_strip, 0, red, green, blue);
    led_strip_refresh(s_strip);
}

static void led_task(void *arg)
{
    (void)arg;

    while (true) {
        robo_snapshot_t snapshot;
        app_state_get(&snapshot);
        bool blink = ((esp_timer_get_time() / 1000) / 450) % 2 == 0;
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;

        if (snapshot.muted) {
            red = 255;
        } else if (reminders_alarm_active()) {
            red = 255;
            green = 160;
        } else if (snapshot.phase == ROBO_PHASE_PROVISIONING) {
            blue = 255;
            green = blink ? 120 : 0;
        } else if (snapshot.phase == ROBO_PHASE_OFFLINE || snapshot.phase == ROBO_PHASE_ERROR) {
            red = blink ? 255 : 40;
        } else if (snapshot.phase == ROBO_PHASE_CONNECTING || snapshot.phase == ROBO_PHASE_BOOT) {
            blue = blink ? 255 : 30;
        } else if (snapshot.phase == ROBO_PHASE_LISTENING) {
            green = 255;
        } else if (snapshot.phase == ROBO_PHASE_THINKING) {
            red = blink ? 180 : 40;
            blue = blink ? 255 : 60;
        } else if (snapshot.phase == ROBO_PHASE_SPEAKING) {
            blue = 255;
            green = 90;
        } else {
            blue = 120;
        }

        uint16_t scale = CONFIG_ROBO_LED_BRIGHTNESS;
        apply_color(
            (uint8_t)(red * scale / 255),
            (uint8_t)(green * scale / 255),
            (uint8_t)(blue * scale / 255)
        );

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
#endif

esp_err_t led_init(void)
{
#if CONFIG_ROBO_LED_STRIP_GPIO < 0
    return ESP_OK;
#else
    if (s_ready) {
        return ESP_OK;
    }

    led_strip_config_t strip_config = {
        .strip_gpio_num = CONFIG_ROBO_LED_STRIP_GPIO,
        .max_leds = 1,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model = LED_MODEL_WS2812,
        .flags = {
            .invert_out = false,
        },
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .mem_block_symbols = 64,
        .flags = {
            .with_dma = false,
        },
    };

    esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &s_strip);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "LED init failed: %s", esp_err_to_name(err));
        return err;
    }

    led_strip_clear(s_strip);
    s_ready = true;

    BaseType_t created = xTaskCreatePinnedToCore(
        led_task,
        "led",
        3072,
        NULL,
        2,
        NULL,
        0
    );
    if (created != pdPASS) {
        s_ready = false;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
#endif
}
