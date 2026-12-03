#include "ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_state.h"
#include "display.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "ota.h"

typedef enum {
    UI_MODE_HOME = 0,
    UI_MODE_PROVISIONING,
    UI_MODE_TIMER,
    UI_MODE_ALARM,
    UI_MODE_MESSAGE,
    UI_MODE_METER,
    UI_MODE_ERROR,
} ui_mode_t;

static const uint32_t COLOR_BACKGROUND = 0x000000;
static const uint32_t COLOR_WHITE = 0xffffff;
static const uint32_t COLOR_MUTED = 0xb0b0b0;
static const uint32_t COLOR_BLUE = 0x3b82f6;
static const uint32_t COLOR_GREEN = 0x22c55e;
static const uint32_t COLOR_AMBER = 0xf59e0b;
static const uint32_t COLOR_RED = 0xef4444;
static const uint32_t COLOR_PURPLE = 0xa855f7;

static lv_obj_t *s_home;
static lv_obj_t *s_timer_screen;
static lv_obj_t *s_alarm_screen;
static lv_obj_t *s_message_screen;
static lv_obj_t *s_meter_screen;
static lv_obj_t *s_provision_screen;
static lv_obj_t *s_error_screen;
static lv_obj_t *s_status;
static lv_obj_t *s_clock;
static lv_obj_t *s_date;
static lv_obj_t *s_primary;
static lv_obj_t *s_timer_title;
static lv_obj_t *s_timer_countdown;
static lv_obj_t *s_timer_label;
static lv_obj_t *s_alarm_title;
static lv_obj_t *s_alarm_body;
static lv_obj_t *s_message_title;
static lv_obj_t *s_message_body;
static lv_obj_t *s_meter_title;
static lv_obj_t *s_meter_state;
static lv_obj_t *s_meter_bar;
static lv_obj_t *s_meter_value;
static lv_obj_t *s_provision_title;
static lv_obj_t *s_provision_device;
static lv_obj_t *s_provision_pop;
static lv_obj_t *s_provision_detail;
static lv_obj_t *s_provision_qr;
static lv_obj_t *s_provision_qr_bg;
static lv_obj_t *s_error_title;
static lv_obj_t *s_error_body;
static ui_mode_t s_mode;
static bool s_ui_ready;
static int64_t s_timer_deadline_ms;
static char s_primary_text[256];

static lv_obj_t *make_label(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    uint32_t color,
    int x,
    int y,
    int width,
    int height,
    lv_text_align_t align
)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, width, height);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(label, align, 0);
    return label;
}

static lv_obj_t *make_screen(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}

static void update_clock_locked(void)
{
    if (s_clock == NULL || s_date == NULL) {
        return;
    }

    time_t now = time(NULL);
    if (now < 1700000000) {
        lv_label_set_text(s_clock, "--:--");
        lv_label_set_text(s_date, "");
        return;
    }

    struct tm local = {0};
    localtime_r(&now, &local);
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%H:%M", &local);
    lv_label_set_text(s_clock, buffer);
    strftime(buffer, sizeof(buffer), "%a %d %b", &local);
    lv_label_set_text(s_date, buffer);
}

static const char *status_text(robo_phase_t phase, bool muted)
{
    if (muted) {
        return "Muted";
    }

    switch (phase) {
        case ROBO_PHASE_BOOT:
            return "Starting";
        case ROBO_PHASE_PROVISIONING:
            return "Setup";
        case ROBO_PHASE_CONNECTING:
            return "Connecting";
        case ROBO_PHASE_IDLE:
            return "Ready";
        case ROBO_PHASE_LISTENING:
            return "Listening";
        case ROBO_PHASE_THINKING:
            return "Thinking";
        case ROBO_PHASE_SPEAKING:
            return "Speaking";
        case ROBO_PHASE_ERROR:
            return "Error";
        case ROBO_PHASE_OFFLINE:
            return "Offline";
    }

    return "Robo";
}

static uint32_t status_color(robo_phase_t phase, bool muted)
{
    if (muted || phase == ROBO_PHASE_ERROR || phase == ROBO_PHASE_OFFLINE) {
        return COLOR_RED;
    }

    if (phase == ROBO_PHASE_LISTENING) {
        return COLOR_GREEN;
    }

    if (phase == ROBO_PHASE_THINKING) {
        return COLOR_PURPLE;
    }

    if (phase == ROBO_PHASE_SPEAKING) {
        return COLOR_BLUE;
    }

    if (phase == ROBO_PHASE_PROVISIONING || phase == ROBO_PHASE_CONNECTING) {
        return COLOR_AMBER;
    }

    return COLOR_BLUE;
}

static void update_status_locked(void)
{
    if (s_status == NULL) {
        return;
    }

    robo_snapshot_t snapshot;
    app_state_get(&snapshot);
    lv_label_set_text(s_status, status_text(snapshot.phase, snapshot.muted));
    lv_obj_set_style_text_color(
        s_status,
        lv_color_hex(status_color(snapshot.phase, snapshot.muted)),
        0
    );
}

static void load_mode_locked(ui_mode_t mode)
{
    s_mode = mode;

    if (!s_ui_ready) {
        return;
    }

    switch (mode) {
        case UI_MODE_HOME:
            lv_scr_load(s_home);
            break;
        case UI_MODE_PROVISIONING:
            lv_scr_load(s_provision_screen);
            break;
        case UI_MODE_TIMER:
            lv_scr_load(s_timer_screen);
            break;
        case UI_MODE_ALARM:
            lv_scr_load(s_alarm_screen);
            break;
        case UI_MODE_MESSAGE:
            lv_scr_load(s_message_screen);
            break;
        case UI_MODE_METER:
            lv_scr_load(s_meter_screen);
            break;
        case UI_MODE_ERROR:
            lv_scr_load(s_error_screen);
            break;
    }

    update_status_locked();
}

static void format_remaining(char *out, size_t out_len, int64_t seconds)
{
    if (seconds < 0) {
        seconds = 0;
    }

    int64_t days = seconds / 86400;
    int64_t hours = (seconds % 86400) / 3600;
    int64_t minutes = (seconds % 3600) / 60;
    int64_t remaining_seconds = seconds % 60;

    if (days > 0) {
        snprintf(out, out_len, "%lldd %02lldh", (long long)days, (long long)hours);
    } else if (hours > 0) {
        snprintf(
            out,
            out_len,
            "%02lld:%02lld:%02lld",
            (long long)hours,
            (long long)minutes,
            (long long)remaining_seconds
        );
    } else {
        snprintf(out, out_len, "%02lld:%02lld", (long long)minutes, (long long)remaining_seconds);
    }
}

static void update_timer_locked(void)
{
    if (s_timer_countdown == NULL || s_mode != UI_MODE_TIMER) {
        return;
    }

    int64_t now_ms = esp_timer_get_time() / 1000;
    int64_t remaining = (s_timer_deadline_ms - now_ms) / 1000;
    char buffer[32];
    format_remaining(buffer, sizeof(buffer), remaining);
    lv_label_set_text(s_timer_countdown, buffer);
}

static void ui_tick(lv_timer_t *timer)
{
    (void)timer;
    update_clock_locked();
    update_timer_locked();
}

esp_err_t ui_init(void)
{
    if (!display_is_ready()) {
        return ESP_OK;
    }

    if (!display_lock(2000)) {
        return ESP_ERR_TIMEOUT;
    }

    s_home = make_screen();
    s_timer_screen = make_screen();
    s_alarm_screen = make_screen();
    s_message_screen = make_screen();
    s_meter_screen = make_screen();
    s_provision_screen = make_screen();
    s_error_screen = make_screen();

    s_status = make_label(
        s_home, "Starting", &lv_font_montserrat_12, COLOR_BLUE,
        0, 0, 64, 14, LV_TEXT_ALIGN_LEFT
    );
    s_clock = make_label(
        s_home, "--:--", &lv_font_montserrat_28, COLOR_WHITE,
        0, 14, 128, 30, LV_TEXT_ALIGN_CENTER
    );
    s_date = make_label(
        s_home, "", &lv_font_montserrat_12, COLOR_MUTED,
        64, 0, 64, 14, LV_TEXT_ALIGN_RIGHT
    );
    s_primary = make_label(
        s_home, "Robo is ready", &lv_font_montserrat_12, COLOR_WHITE,
        0, 46, 128, 18, LV_TEXT_ALIGN_CENTER
    );

    s_timer_title = make_label(
        s_timer_screen, "", &lv_font_montserrat_12, COLOR_WHITE,
        0, 0, 128, 12, LV_TEXT_ALIGN_CENTER
    );
    s_timer_countdown = make_label(
        s_timer_screen, "00:00", &lv_font_montserrat_28, COLOR_BLUE,
        0, 12, 128, 28, LV_TEXT_ALIGN_CENTER
    );
    s_timer_label = make_label(
        s_timer_screen, "", &lv_font_montserrat_12, COLOR_MUTED,
        0, 40, 128, 24, LV_TEXT_ALIGN_CENTER
    );

    s_alarm_title = make_label(
        s_alarm_screen, "", &lv_font_montserrat_14, COLOR_AMBER,
        0, 2, 128, 16, LV_TEXT_ALIGN_CENTER
    );
    s_alarm_body = make_label(
        s_alarm_screen, "", &lv_font_montserrat_12, COLOR_WHITE,
        0, 18, 128, 46, LV_TEXT_ALIGN_CENTER
    );

    s_message_title = make_label(
        s_message_screen, "Message", &lv_font_montserrat_14, COLOR_AMBER,
        0, 0, 128, 28, LV_TEXT_ALIGN_CENTER
    );
    s_message_body = make_label(
        s_message_screen, "", &lv_font_montserrat_12, COLOR_WHITE,
        0, 28, 128, 36, LV_TEXT_ALIGN_CENTER
    );

    s_meter_title = make_label(
        s_meter_screen, "Mic level", &lv_font_montserrat_12, COLOR_WHITE,
        0, 0, 128, 14, LV_TEXT_ALIGN_CENTER
    );
    s_meter_state = make_label(
        s_meter_screen, "Listening...", &lv_font_montserrat_12, COLOR_MUTED,
        0, 14, 128, 14, LV_TEXT_ALIGN_CENTER
    );
    s_meter_bar = lv_bar_create(s_meter_screen);
    lv_obj_set_pos(s_meter_bar, 8, 32);
    lv_obj_set_size(s_meter_bar, 112, 16);
    lv_bar_set_range(s_meter_bar, 0, 100);
    lv_bar_set_value(s_meter_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_meter_bar, lv_color_hex(0x303030), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_meter_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_meter_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_meter_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(s_meter_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_meter_bar, lv_color_hex(COLOR_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_meter_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_meter_bar, 4, LV_PART_INDICATOR);
    s_meter_value = make_label(
        s_meter_screen, "0%", &lv_font_montserrat_14, COLOR_WHITE,
        0, 50, 128, 14, LV_TEXT_ALIGN_CENTER
    );

    s_provision_qr_bg = lv_obj_create(s_provision_screen);
    lv_obj_set_pos(s_provision_qr_bg, 2, 3);
    lv_obj_set_size(s_provision_qr_bg, 58, 58);
    lv_obj_set_style_bg_color(s_provision_qr_bg, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(s_provision_qr_bg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_provision_qr_bg, 0, 0);
    lv_obj_set_style_radius(s_provision_qr_bg, 0, 0);
    lv_obj_set_style_pad_all(s_provision_qr_bg, 0, 0);
    lv_obj_clear_flag(s_provision_qr_bg, LV_OBJ_FLAG_SCROLLABLE);

    s_provision_qr = lv_qrcode_create(
        s_provision_qr_bg, 50, lv_color_black(), lv_color_white()
    );
    lv_obj_set_pos(s_provision_qr, 4, 4);

    s_provision_title = make_label(
        s_provision_screen, "SET UP", &lv_font_montserrat_12, COLOR_WHITE,
        62, 2, 64, 14, LV_TEXT_ALIGN_LEFT
    );
    s_provision_device = make_label(
        s_provision_screen, "SCAN", &lv_font_montserrat_12, COLOR_MUTED,
        62, 18, 64, 14, LV_TEXT_ALIGN_LEFT
    );
    s_provision_pop = make_label(
        s_provision_screen, "ROBO APP", &lv_font_montserrat_12, COLOR_AMBER,
        62, 32, 64, 14, LV_TEXT_ALIGN_LEFT
    );
    s_provision_detail = make_label(
        s_provision_screen, "", &lv_font_montserrat_12, COLOR_MUTED,
        62, 48, 64, 14, LV_TEXT_ALIGN_LEFT
    );

    s_error_title = make_label(
        s_error_screen, "", &lv_font_montserrat_14, COLOR_RED,
        0, 6, 128, 16, LV_TEXT_ALIGN_CENTER
    );
    s_error_body = make_label(
        s_error_screen, "", &lv_font_montserrat_12, COLOR_WHITE,
        0, 22, 128, 42, LV_TEXT_ALIGN_CENTER
    );

    s_ui_ready = true;
    s_mode = UI_MODE_HOME;
    load_mode_locked(UI_MODE_HOME);
    update_clock_locked();
    update_status_locked();

    lv_timer_create(ui_tick, 1000, NULL);
    display_unlock();

    app_state_add_listener(ui_state_changed, NULL);
    return ESP_OK;
}

void ui_show_provisioning(
    const char *device_id,
    const char *pop,
    const char *service_name,
    const char *detail
)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        (void)pop;

        if (s_provision_qr != NULL && device_id != NULL && device_id[0] != '\0') {
            if (lv_qrcode_update(
                    s_provision_qr,
                    device_id,
                    (uint32_t)strlen(device_id)
                ) != LV_RES_OK) {
                lv_label_set_text(s_provision_device, "QR ERROR");
            }
        }

        if (service_name != NULL) {
            lv_label_set_text(s_provision_device, "SCAN");
            lv_label_set_text(s_provision_pop, "ROBO APP");
        }

        char short_id[8] = "";
        if (device_id != NULL) {
            size_t length = strlen(device_id);
            if (length > 4) {
                snprintf(short_id, sizeof(short_id), "%s", device_id + length - 4);
            } else {
                snprintf(short_id, sizeof(short_id), "%s", device_id);
            }
        }
        lv_label_set_text(s_provision_detail, short_id);
        (void)detail;
        load_mode_locked(UI_MODE_PROVISIONING);
    }

    display_unlock();
}

void ui_show_home(void)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        load_mode_locked(UI_MODE_HOME);
    }
    display_unlock();
}

void ui_set_transcript(const char *text)
{
    if (!display_is_ready() || !display_lock(200)) {
        return;
    }

    if (s_ui_ready && s_primary != NULL) {
        lv_label_set_text(s_primary, text != NULL ? text : "");
    }
    display_unlock();
}

void ui_show_message(const char *title, const char *body)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        lv_label_set_text(
            s_message_title,
            title != NULL && title[0] != '\0' ? title : "Message"
        );
        lv_label_set_text(s_message_body, body != NULL ? body : "");
        load_mode_locked(UI_MODE_MESSAGE);
    }
    display_unlock();
}

static uint32_t meter_color(int level)
{
    if (level >= 90) {
        return COLOR_RED;
    }
    if (level >= 70) {
        return COLOR_AMBER;
    }
    return COLOR_GREEN;
}

static void meter_apply_locked(int level_percent)
{
    if (level_percent < 0) {
        level_percent = 0;
    }
    if (level_percent > 100) {
        level_percent = 100;
    }

    lv_bar_set_value(s_meter_bar, level_percent, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(
        s_meter_bar,
        lv_color_hex(meter_color(level_percent)),
        LV_PART_INDICATOR
    );

    char buffer[8];
    snprintf(buffer, sizeof(buffer), "%d%%", level_percent);
    lv_label_set_text(s_meter_value, buffer);
}

void ui_show_meter(const char *state, int level_percent)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        lv_label_set_text(s_meter_state, state != NULL ? state : "");
        meter_apply_locked(level_percent);
        load_mode_locked(UI_MODE_METER);
    }
    display_unlock();
}

void ui_update_meter(int level_percent)
{
    if (!display_is_ready() || !display_lock(200)) {
        return;
    }

    if (s_ui_ready && s_mode == UI_MODE_METER) {
        meter_apply_locked(level_percent);
    }
    display_unlock();
}

void ui_show_display(const robo_server_message_t *message)
{
    if (message == NULL) {
        return;
    }

    if (strcmp(message->display_kind, "timer") == 0 ||
        strcmp(message->display_kind, "study") == 0 ||
        strcmp(message->display_kind, "exam") == 0) {
        time_t due = 0;
        int seconds = message->duration_seconds;
        if (message->due_at[0] != '\0' && robo_protocol_parse_iso8601(message->due_at, &due)) {
            time_t now = time(NULL);
            seconds = due > now ? (int)(due - now) : 0;
        }

        const char *title = message->title[0] != '\0' ? message->title : "Robo timer";
        ui_show_timer(title, message->body, seconds, 0);
        return;
    }

    if (strcmp(message->display_kind, "alarm") == 0) {
        ui_show_alarm(message->title, message->body);
        return;
    }

    ui_show_message(
        message->title[0] != '\0' ? message->title : "Robo",
        message->body
    );
}

void ui_show_class_alert(const robo_server_message_t *message)
{
    if (message == NULL) {
        return;
    }

    char time_text[16] = {0};
    time_t starts = 0;
    if (message->starts_at[0] != '\0' &&
        robo_protocol_parse_iso8601(message->starts_at, &starts)) {
        struct tm local = {0};
        localtime_r(&starts, &local);
        strftime(time_text, sizeof(time_text), "%H:%M", &local);
    }

    if (message->room[0] != '\0' && time_text[0] != '\0') {
        snprintf(
            s_primary_text,
            sizeof(s_primary_text),
            "Next: %s %s %s",
            message->class_title,
            time_text,
            message->room
        );
    } else if (message->room[0] != '\0') {
        snprintf(
            s_primary_text,
            sizeof(s_primary_text),
            "Next: %s %s",
            message->class_title,
            message->room
        );
    } else if (message->minutes_until > 0) {
        snprintf(
            s_primary_text,
            sizeof(s_primary_text),
            "Next: %s in %d min",
            message->class_title,
            message->minutes_until
        );
    } else {
        snprintf(s_primary_text, sizeof(s_primary_text), "Next: %s", message->class_title);
    }

    if (!display_is_ready() || !display_lock(200)) {
        return;
    }

    if (s_ui_ready) {
        lv_label_set_text(s_primary, s_primary_text);
    }
    display_unlock();
}

void ui_show_alarm(const char *title, const char *body)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        lv_label_set_text(s_alarm_title, title != NULL && title[0] != '\0' ? title : "Reminder");
        lv_label_set_text(s_alarm_body, body != NULL ? body : "");
        load_mode_locked(UI_MODE_ALARM);
    }
    display_unlock();
}

void ui_show_timer(const char *title, const char *label, int seconds, time_t due_at)
{
    if (due_at > 0) {
        time_t now = time(NULL);
        if (due_at > now) {
            seconds = (int)(due_at - now);
        } else {
            seconds = 0;
        }
    }

    if (seconds < 0) {
        seconds = 0;
    }

    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        s_timer_deadline_ms = esp_timer_get_time() / 1000 + (int64_t)seconds * 1000;
        lv_label_set_text(
            s_timer_title,
            title != NULL && title[0] != '\0' ? title : "Timer"
        );
        lv_label_set_text(s_timer_label, label != NULL ? label : "");
        load_mode_locked(UI_MODE_TIMER);
        update_timer_locked();
    }
    display_unlock();
}

void ui_clear_timer(void)
{
    if (!display_is_ready() || !display_lock(200)) {
        return;
    }

    if (s_ui_ready && s_mode == UI_MODE_TIMER) {
        load_mode_locked(UI_MODE_HOME);
    }
    display_unlock();
}

void ui_show_error(const char *title, const char *body)
{
    if (!display_is_ready() || !display_lock(500)) {
        return;
    }

    if (s_ui_ready) {
        lv_label_set_text(s_error_title, title != NULL ? title : "Error");
        lv_label_set_text(s_error_body, body != NULL ? body : "");
        load_mode_locked(UI_MODE_ERROR);
    }
    display_unlock();
}

void ui_state_changed(void *context)
{
    (void)context;

    if (!display_is_ready() || !display_lock(200)) {
        return;
    }

    if (s_ui_ready) {
        robo_snapshot_t snapshot;
        app_state_get(&snapshot);

        const bool leave_error =
            s_mode == UI_MODE_ERROR &&
            snapshot.phase != ROBO_PHASE_ERROR &&
            snapshot.phase != ROBO_PHASE_OFFLINE;
        const bool leave_provisioning =
            s_mode == UI_MODE_PROVISIONING &&
            snapshot.phase != ROBO_PHASE_PROVISIONING;

        if ((leave_error || leave_provisioning) && !ota_is_running()) {
            load_mode_locked(UI_MODE_HOME);
        } else {
            update_status_locked();
        }
    }

    display_unlock();
}
