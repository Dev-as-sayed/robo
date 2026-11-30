#include "robo_bench.h"

#include <stdio.h>
#include <string.h>

#include "bench_config.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"

#define OLED_WIDTH BENCH_OLED_WIDTH
#define OLED_HEIGHT BENCH_OLED_HEIGHT
#define OLED_PAGES ((OLED_HEIGHT + 7) / 8)
#define OLED_DRAW_LINES 8
#define OLED_BRIGHTNESS_THRESHOLD 64

#if BENCH_OLED_SH1106
#define OLED_COLUMN_OFFSET 2
#else
#define OLED_COLUMN_OFFSET 0
#endif

static const char *TAG = "bench_oled";
static SemaphoreHandle_t s_lock;
static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_dev;
static lv_disp_draw_buf_t s_draw_buffer;
static lv_color_t *s_buffer;
static uint8_t s_framebuffer[OLED_PAGES][OLED_WIDTH];
static lv_obj_t *s_title;
static lv_obj_t *s_line1;
static lv_obj_t *s_line2;
static lv_obj_t *s_bar;
static bool s_ready;

static lv_obj_t *make_label(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    uint32_t color,
    int x,
    int y,
    int width,
    int height
)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, width, height);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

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
#if BENCH_OLED_SH1106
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
        .sda_io_num = BENCH_OLED_SDA_GPIO,
        .scl_io_num = BENCH_OLED_SCL_GPIO,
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
        .device_address = BENCH_OLED_I2C_ADDR,
        .scl_speed_hz = BENCH_OLED_I2C_HZ,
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

static bool oled_lock(uint32_t timeout_ms)
{
    if (s_lock == NULL) {
        return false;
    }

    TickType_t timeout = timeout_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lock, timeout) == pdTRUE;
}

static void oled_unlock(void)
{
    if (s_lock != NULL) {
        xSemaphoreGiveRecursive(s_lock);
    }
}

static void display_task(void *arg)
{
    (void)arg;

    while (true) {
        if (oled_lock(50)) {
            lv_timer_handler();
            oled_unlock();
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static uint32_t meter_color(int level)
{
    if (level >= 90) {
        return 0xef4444;
    }
    if (level >= 70) {
        return 0xf59e0b;
    }
    return 0x22c55e;
}

static void apply_level_locked(int level_percent)
{
    if (level_percent < 0) {
        level_percent = 0;
    }
    if (level_percent > 100) {
        level_percent = 100;
    }

    lv_bar_set_value(s_bar, level_percent, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(
        s_bar,
        lv_color_hex(meter_color(level_percent)),
        LV_PART_INDICATOR
    );

    char buffer[24];
    snprintf(buffer, sizeof(buffer), "LEVEL %d%%", level_percent);
    lv_label_set_text(s_line2, buffer);
}

esp_err_t bench_oled_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    s_lock = xSemaphoreCreateRecursiveMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = oled_bus_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C init failed: %s", esp_err_to_name(err));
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

    size_t pixels = (size_t)OLED_WIDTH * OLED_DRAW_LINES;
    s_buffer = heap_caps_malloc(pixels * sizeof(lv_color_t), MALLOC_CAP_DEFAULT);
    if (s_buffer == NULL) {
        return ESP_ERR_NO_MEM;
    }

    lv_disp_draw_buf_init(&s_draw_buffer, s_buffer, NULL, pixels);

    static lv_disp_drv_t driver;
    lv_disp_drv_init(&driver);
    driver.hor_res = OLED_WIDTH;
    driver.ver_res = OLED_HEIGHT;
    driver.flush_cb = flush_cb;
    driver.draw_buf = &s_draw_buffer;
    lv_disp_drv_register(&driver);

    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    s_title = make_label(
        screen, "BENCH", &lv_font_montserrat_14, 0xffffff,
        0, 0, OLED_WIDTH, 16
    );
    s_line1 = make_label(
        screen, "", &lv_font_montserrat_12, 0xb0b0b0,
        0, 16, OLED_WIDTH, 14
    );
    s_bar = lv_bar_create(screen);
    lv_obj_set_pos(s_bar, 8, 32);
    lv_obj_set_size(s_bar, OLED_WIDTH - 16, 16);
    lv_bar_set_range(s_bar, 0, 100);
    lv_bar_set_value(s_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(0x303030), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(s_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bar, lv_color_hex(0x22c55e), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_bar, 4, LV_PART_INDICATOR);
    s_line2 = make_label(
        screen, "LEVEL 0%", &lv_font_montserrat_12, 0xffffff,
        0, 50, OLED_WIDTH, 14
    );

    lv_scr_load(screen);

    s_ready = true;

    BaseType_t created = xTaskCreatePinnedToCore(
        display_task,
        "bench_oled",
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

    ESP_LOGI(TAG, "OLED ready: %s 128x64, SDA=%d SCL=%d addr=0x%02X",
             BENCH_OLED_SH1106 ? "SH1106" : "SSD1306",
             BENCH_OLED_SDA_GPIO,
             BENCH_OLED_SCL_GPIO,
             BENCH_OLED_I2C_ADDR);
    return ESP_OK;
}

void bench_oled_set_status(const char *title, const char *state, int level_percent)
{
    if (!s_ready || !oled_lock(200)) {
        return;
    }

    lv_label_set_text(s_title, title != NULL ? title : "");
    lv_label_set_text(s_line1, state != NULL ? state : "");
    apply_level_locked(level_percent);
    oled_unlock();
}

void bench_oled_set_level(int level_percent)
{
    if (!s_ready || !oled_lock(200)) {
        return;
    }

    apply_level_locked(level_percent);
    oled_unlock();
}

void bench_oled_set_lines(const char *line1, const char *line2)
{
    if (!s_ready || !oled_lock(200)) {
        return;
    }

    lv_label_set_text(s_line1, line1 != NULL ? line1 : "");
    lv_label_set_text(s_line2, line2 != NULL ? line2 : "");
    oled_unlock();
}
