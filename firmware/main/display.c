#include "display.h"

#include <string.h>

#include "app_config.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "ui.h"

#define DISPLAY_DRAW_LINES 8
#define OLED_PAGES ((CONFIG_ROBO_DISPLAY_HEIGHT + 7) / 8)
#define OLED_WIDTH CONFIG_ROBO_DISPLAY_WIDTH
#define OLED_HEIGHT CONFIG_ROBO_DISPLAY_HEIGHT
#define OLED_BRIGHTNESS_THRESHOLD 64

#if CONFIG_ROBO_OLED_CONTROLLER_SH1106
#define OLED_COLUMN_OFFSET 2
#else
#define OLED_COLUMN_OFFSET 0
#endif

static const char *TAG = "display";
static SemaphoreHandle_t s_lock;
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;
static lv_disp_draw_buf_t s_draw_buffer;
static lv_color_t *s_buffer_a;
static uint8_t s_framebuffer[OLED_PAGES][OLED_WIDTH];
static bool s_ready;

static esp_err_t oled_cmds(const uint8_t *commands, size_t count)
{
    uint8_t buffer[64];

    if (s_dev == NULL || commands == NULL || count == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if (count + 1 > sizeof(buffer)) {
        return ESP_ERR_INVALID_SIZE;
    }

    buffer[0] = 0x00;
    memcpy(buffer + 1, commands, count);
    return i2c_master_transmit(s_dev, buffer, count + 1, 100);
}

static esp_err_t oled_data(const uint8_t *data, size_t count)
{
    uint8_t buffer[OLED_WIDTH + 1];

    if (s_dev == NULL || data == NULL || count == 0) {
        return ESP_ERR_INVALID_STATE;
    }

    if (count + 1 > sizeof(buffer)) {
        return ESP_ERR_INVALID_SIZE;
    }

    buffer[0] = 0x40;
    memcpy(buffer + 1, data, count);
    return i2c_master_transmit(s_dev, buffer, count + 1, 100);
}

static esp_err_t oled_init_sequence(void)
{
    const uint8_t init[] = {
        0xAE,
        0xD5, 0x80,
        0xA8, (uint8_t)(OLED_HEIGHT - 1),
        0xD3, 0x00,
        0x40,
#if CONFIG_ROBO_OLED_CONTROLLER_SH1106
        0xAD, 0x8B,
#else
        0x8D, 0x14,
        0x20, 0x02,
#endif
        0xA1,
        0xC8,
        0xDA, (uint8_t)(OLED_HEIGHT == 32 ? 0x02 : 0x12),
        0x81, 0xCF,
        0xD9, 0xF1,
        0xDB, 0x40,
        0xA4,
        0xA6,
        0x2E,
        0xAF,
    };

    esp_err_t err = oled_cmds(init, sizeof(init));
    if (err != ESP_OK) {
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
}

static esp_err_t oled_bus_init(void)
{
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_ROBO_DISPLAY_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_ROBO_DISPLAY_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags = {
            .enable_internal_pullup = true,
        },
    };

    esp_err_t err = i2c_new_master_bus(&bus_config, &s_bus);
    if (err != ESP_OK) {
        return err;
    }

    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = CONFIG_ROBO_DISPLAY_I2C_ADDR,
        .scl_speed_hz = CONFIG_ROBO_DISPLAY_I2C_HZ,
    };

    return i2c_master_bus_add_device(s_bus, &device_config, &s_dev);
}

static void oled_flush_page(int page, int x1, int x2)
{
    if (page < 0 || page >= OLED_PAGES) {
        return;
    }

    if (x1 < 0) {
        x1 = 0;
    }
    if (x2 >= OLED_WIDTH) {
        x2 = OLED_WIDTH - 1;
    }
    if (x1 > x2) {
        return;
    }

    const uint8_t column = (uint8_t)(x1 + OLED_COLUMN_OFFSET);
    const uint8_t commands[] = {
        (uint8_t)(0xB0 | page),
        (uint8_t)(0x00 | (column & 0x0F)),
        (uint8_t)(0x10 | ((column >> 4) & 0x0F)),
    };

    if (oled_cmds(commands, sizeof(commands)) != ESP_OK) {
        return;
    }

    oled_data(&s_framebuffer[page][x1], (size_t)(x2 - x1 + 1));
}

static void flush_cb(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *color)
{
    if (s_dev == NULL) {
        lv_disp_flush_ready(driver);
        return;
    }

    int x1 = area->x1;
    int y1 = area->y1;
    int x2 = area->x2;
    int y2 = area->y2;

    if (x1 < 0) {
        x1 = 0;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (x2 >= OLED_WIDTH) {
        x2 = OLED_WIDTH - 1;
    }
    if (y2 >= OLED_HEIGHT) {
        y2 = OLED_HEIGHT - 1;
    }

    for (int y = y1; y <= y2; y++) {
        const int page = y / 8;
        const uint8_t mask = (uint8_t)(1U << (y % 8));

        for (int x = x1; x <= x2; x++) {
            if (lv_color_brightness(*color) >= OLED_BRIGHTNESS_THRESHOLD) {
                s_framebuffer[page][x] |= mask;
            } else {
                s_framebuffer[page][x] &= (uint8_t)~mask;
            }
            color++;
        }
    }

    for (int page = y1 / 8; page <= y2 / 8; page++) {
        oled_flush_page(page, x1, x2);
    }

    lv_disp_flush_ready(driver);
}

static void display_task(void *arg)
{
    (void)arg;
    esp_task_wdt_add(NULL);

    while (true) {
        if (display_lock(50)) {
            lv_timer_handler();
            display_unlock();
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

esp_err_t display_init(void)
{
#if !CONFIG_ROBO_ENABLE_DISPLAY
    return ESP_OK;
#else
    if (s_ready) {
        return ESP_OK;
    }

    s_lock = xSemaphoreCreateRecursiveMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = oled_bus_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED I2C init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = oled_init_sequence();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OLED init failed: %s", esp_err_to_name(err));
        return err;
    }

    memset(s_framebuffer, 0, sizeof(s_framebuffer));
    for (int page = 0; page < OLED_PAGES; page++) {
        oled_flush_page(page, 0, OLED_WIDTH - 1);
    }

    lv_init();

    size_t pixels = (size_t)OLED_WIDTH * DISPLAY_DRAW_LINES;
    s_buffer_a = heap_caps_malloc(pixels * sizeof(lv_color_t), MALLOC_CAP_DEFAULT);
    if (s_buffer_a == NULL) {
        return ESP_ERR_NO_MEM;
    }

    lv_disp_draw_buf_init(&s_draw_buffer, s_buffer_a, NULL, pixels);

    static lv_disp_drv_t driver;
    lv_disp_drv_init(&driver);
    driver.hor_res = OLED_WIDTH;
    driver.ver_res = OLED_HEIGHT;
    driver.flush_cb = flush_cb;
    driver.draw_buf = &s_draw_buffer;
    lv_disp_drv_register(&driver);

    s_ready = true;

    BaseType_t created = xTaskCreatePinnedToCore(
        display_task,
        "display",
        4096,
        NULL,
        3,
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

bool display_is_ready(void)
{
    return s_ready;
}

bool display_lock(uint32_t timeout_ms)
{
    if (s_lock == NULL) {
        return false;
    }

    TickType_t timeout = timeout_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lock, timeout) == pdTRUE;
}

void display_unlock(void)
{
    if (s_lock != NULL) {
        xSemaphoreGiveRecursive(s_lock);
    }
}
