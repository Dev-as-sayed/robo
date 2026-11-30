#include "console.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "audio_io.h"
#include "config_store.h"
#include "driver/uart.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "ui.h"

#define MESSAGE_KEY "user_msg"
#define MESSAGE_MAX ROBO_UI_TEXT_MAX
#define MIC_CHUNK_FRAMES 512

static const char *TAG = "console";
static bool s_ready;

static void join_args(int argc, char **argv, char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    out[0] = '\0';
    size_t used = 0;

    for (int index = 1; index < argc; index++) {
        size_t length = strlen(argv[index]);
        size_t separator = index > 1 ? 1 : 0;

        if (used + separator + length + 1 > out_len) {
            break;
        }

        if (separator > 0) {
            out[used++] = ' ';
        }

        memcpy(out + used, argv[index], length);
        used += length;
        out[used] = '\0';
    }
}

static void pipe_to_newline(char *text)
{
    if (text == NULL) {
        return;
    }

    for (char *cursor = text; *cursor != '\0'; cursor++) {
        if (*cursor == '|') {
            *cursor = '\n';
        }
    }
}

static int rms_to_percent(int rms)
{
    if (rms <= 0) {
        return 0;
    }

    float db = 20.0f * log10f((float)rms / 32768.0f);
    float percent = (db + 60.0f) * 100.0f / 60.0f;
    if (percent < 0.0f) {
        percent = 0.0f;
    }
    if (percent > 100.0f) {
        percent = 100.0f;
    }

    return (int)percent;
}

void console_get_message(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    if (!config_store_get_string(MESSAGE_KEY, out, out_len) || out[0] == '\0') {
        strlcpy(out, CONFIG_ROBO_STARTUP_MESSAGE, out_len);
    }
}

static esp_err_t console_set_message(const char *text)
{
    if (text == NULL || text[0] == '\0') {
        return config_store_erase_key(MESSAGE_KEY);
    }

    return config_store_set_string(MESSAGE_KEY, text);
}

static int cmd_msg(int argc, char **argv)
{
    char text[MESSAGE_MAX];

    if (argc > 1) {
        join_args(argc, argv, text, sizeof(text));
        pipe_to_newline(text);
    } else {
        console_get_message(text, sizeof(text));
    }

    if (text[0] == '\0') {
        printf("No message set. Use: setmsg <your message>\n");
        return 1;
    }

    ui_show_message("Message", text);
    printf("OLED: %s\n", text);
    return 0;
}

static int cmd_setmsg(int argc, char **argv)
{
    char text[MESSAGE_MAX];

    if (argc > 1) {
        join_args(argc, argv, text, sizeof(text));
        pipe_to_newline(text);
    } else {
        text[0] = '\0';
    }

    esp_err_t err = console_set_message(text);
    if (err != ESP_OK) {
        printf("Could not save message: %s\n", esp_err_to_name(err));
        return 1;
    }

    if (text[0] == '\0') {
        console_get_message(text, sizeof(text));
        printf("Saved message cleared. Default: %s\n", text);
    } else {
        printf("Saved startup message: %s\n", text);
    }

    ui_show_message("Saved message", text);
    return 0;
}

static int cmd_getmsg(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    char text[MESSAGE_MAX];
    console_get_message(text, sizeof(text));
    printf("Startup message: %s\n", text);
    return 0;
}

static int cmd_home(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    ui_show_home();
    printf("OLED: home screen\n");
    return 0;
}

static int cmd_tone(int argc, char **argv)
{
    int frequency = 880;
    int duration = 250;

    if (argc > 1) {
        frequency = atoi(argv[1]);
    }
    if (argc > 2) {
        duration = atoi(argv[2]);
    }

    if (frequency < 100 || frequency > 8000) {
        printf("Frequency must be 100-8000 Hz\n");
        return 1;
    }
    if (duration < 20 || duration > 5000) {
        printf("Duration must be 20-5000 ms\n");
        return 1;
    }

    esp_err_t err = audio_io_play_tone((uint32_t)frequency, (uint32_t)duration);
    if (err != ESP_OK) {
        printf("Tone failed: %s\n", esp_err_to_name(err));
        return 1;
    }

    printf("Played %d Hz for %d ms\n", frequency, duration);
    return 0;
}

static int cmd_volume(int argc, char **argv)
{
    uint8_t volume = audio_io_get_volume();

    if (argc > 1) {
        int requested = atoi(argv[1]);
        if (requested < 0 || requested > 100) {
            printf("Volume must be 0-100\n");
            return 1;
        }
        audio_io_set_volume((uint8_t)requested);
        volume = (uint8_t)requested;
    }

    printf("Volume: %u%%\n", (unsigned)volume);
    return 0;
}

static int cmd_mic(int argc, char **argv)
{
    int seconds = 1;

    if (argc > 1) {
        seconds = atoi(argv[1]);
    }
    if (seconds < 1) {
        seconds = 1;
    }
    if (seconds > 10) {
        seconds = 10;
    }

    int16_t buffer[MIC_CHUNK_FRAMES * CONFIG_ROBO_MIC_CHANNELS];
    uint64_t sum = 0;
    size_t samples = 0;
    const int64_t deadline = esp_timer_get_time() + (int64_t)seconds * 1000000;

    while (esp_timer_get_time() < deadline) {
        size_t frames = audio_io_read_mic(buffer, MIC_CHUNK_FRAMES, pdMS_TO_TICKS(200));
        if (frames == 0) {
            continue;
        }

        for (size_t index = 0; index < frames * CONFIG_ROBO_MIC_CHANNELS; index++) {
            int32_t value = buffer[index];
            sum += (uint64_t)(value * value);
        }
        samples += frames * CONFIG_ROBO_MIC_CHANNELS;
    }

    if (samples == 0) {
        printf("Mic read failed. Check INMP441 SD/SCK/WS wiring.\n");
        return 1;
    }

    int rms = (int)sqrtf((float)sum / (float)samples);
    char detail[32];
    snprintf(detail, sizeof(detail), "RMS: %d", rms);
    ui_show_message("Microphone", detail);
    printf("Mic RMS: %d over %u samples\n", rms, (unsigned)samples);
    return 0;
}

static int cmd_meter(int argc, char **argv)
{
    int seconds = 10;

    if (argc > 1) {
        seconds = atoi(argv[1]);
    }
    if (seconds < 1) {
        seconds = 1;
    }
    if (seconds > 30) {
        seconds = 30;
    }

    int16_t buffer[MIC_CHUNK_FRAMES * CONFIG_ROBO_MIC_CHANNELS];
    int level = 0;
    int peak_rms = 0;
    size_t samples_total = 0;
    int64_t next_oled_us = 0;
    const int64_t deadline = esp_timer_get_time() + (int64_t)seconds * 1000000;

    printf("Mic meter for %d s. Keep the mic and speaker apart.\n", seconds);
    ui_show_meter("Listening...", 0);

    while (esp_timer_get_time() < deadline) {
        size_t frames = audio_io_read_mic(buffer, MIC_CHUNK_FRAMES, pdMS_TO_TICKS(200));
        if (frames == 0) {
            continue;
        }

        const size_t count = frames * CONFIG_ROBO_MIC_CHANNELS;
        uint64_t sum = 0;
        for (size_t index = 0; index < count; index++) {
            int32_t value = buffer[index];
            sum += (uint64_t)(value * value);
        }

        int rms = (int)sqrtf((float)sum / (float)count);
        if (rms > peak_rms) {
            peak_rms = rms;
        }

        int new_level = rms_to_percent(rms);
        level = (level * 3 + new_level) / 4;

        int64_t now = esp_timer_get_time();
        if (now >= next_oled_us) {
            ui_update_meter(level);
            next_oled_us = now + 100000;
        }

        samples_total += count;
    }

    ui_show_home();

    if (samples_total == 0) {
        printf("Mic read failed. Check INMP441 SD/SCK/WS wiring.\n");
        return 1;
    }

    printf("Mic meter done: peak RMS %d (%d%%).\n", peak_rms, rms_to_percent(peak_rms));
    return 0;
}

static int cmd_status(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    char message[MESSAGE_MAX];
    console_get_message(message, sizeof(message));

    printf("Robo firmware serial test\n");
#if CONFIG_ROBO_OLED_CONTROLLER_SH1106
    printf("OLED: SH1106 128x64, I2C SDA=%d SCL=%d addr=0x%02X\n",
           CONFIG_ROBO_DISPLAY_I2C_SDA_GPIO,
           CONFIG_ROBO_DISPLAY_I2C_SCL_GPIO,
           CONFIG_ROBO_DISPLAY_I2C_ADDR);
#else
    printf("OLED: SSD1306 128x64, I2C SDA=%d SCL=%d addr=0x%02X\n",
           CONFIG_ROBO_DISPLAY_I2C_SDA_GPIO,
           CONFIG_ROBO_DISPLAY_I2C_SCL_GPIO,
           CONFIG_ROBO_DISPLAY_I2C_ADDR);
#endif
    printf("I2S: BCLK=%d WS=%d DOUT=%d DIN=%d\n",
           CONFIG_ROBO_I2S_BCLK_GPIO,
           CONFIG_ROBO_I2S_WS_GPIO,
           CONFIG_ROBO_I2S_DOUT_GPIO,
           CONFIG_ROBO_I2S_DIN_GPIO);
    printf("Feedback: keep the mic and speaker apart.\n");
#if CONFIG_ROBO_SERIAL_TEST_MODE
    printf("Serial test mode: on\n");
#else
    printf("Serial test mode: off\n");
#endif
    printf("Startup message: %s\n", message);
    printf("Free heap: %u bytes\n", (unsigned)esp_get_free_heap_size());
    printf("Uptime: %lld ms\n", (long long)(esp_timer_get_time() / 1000));
    return 0;
}

static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    printf("Rebooting...\n");
    vTaskDelay(pdMS_TO_TICKS(100));
    esp_restart();
    return 0;
}

static esp_err_t register_command(
    const char *name,
    const char *help,
    int (*func)(int argc, char **argv)
)
{
    esp_console_cmd_t command = {
        .command = name,
        .help = help,
        .func = func,
    };

    return esp_console_cmd_register(&command);
}

esp_err_t console_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "robo>";
    repl_config.max_cmdline_length = 256;
    repl_config.task_stack_size = 6144;

    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    uart_config.channel = UART_NUM_0;
    uart_config.baud_rate = 115200;
    uart_config.tx_gpio_num = 1;
    uart_config.rx_gpio_num = 3;

    esp_err_t err = esp_console_new_repl_uart(&uart_config, &repl_config, &repl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "console init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_console_register_help_command();

    err = register_command("msg", "Show a message on the OLED: msg <text>", cmd_msg);
    if (err == ESP_OK) {
        err = register_command("setmsg", "Save the startup message: setmsg <text>", cmd_setmsg);
    }
    if (err == ESP_OK) {
        err = register_command("getmsg", "Print the saved startup message", cmd_getmsg);
    }
    if (err == ESP_OK) {
        err = register_command("home", "Return the OLED to the home screen", cmd_home);
    }
    if (err == ESP_OK) {
        err = register_command("tone", "Play a tone: tone [hz] [ms]", cmd_tone);
    }
    if (err == ESP_OK) {
        err = register_command("volume", "Get or set volume: volume [0-100]", cmd_volume);
    }
    if (err == ESP_OK) {
        err = register_command("mic", "Measure mic level: mic [seconds]", cmd_mic);
    }
    if (err == ESP_OK) {
        err = register_command("meter", "Show a live mic level bar: meter [seconds]", cmd_meter);
    }
    if (err == ESP_OK) {
        err = register_command("status", "Show pins and firmware status", cmd_status);
    }
    if (err == ESP_OK) {
        err = register_command("reboot", "Restart the ESP32", cmd_reboot);
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "command registration failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_console_start_repl(repl);
    if (err == ESP_OK) {
        s_ready = true;
        ESP_LOGI(TAG, "serial console ready; type help");
    }

    return err;
}
