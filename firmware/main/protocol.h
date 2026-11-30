#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "app_config.h"
#include "esp_err.h"

typedef enum {
    ROBO_SERVER_MESSAGE_UNKNOWN = 0,
    ROBO_SERVER_MESSAGE_STATE,
    ROBO_SERVER_MESSAGE_TRANSCRIPT,
    ROBO_SERVER_MESSAGE_TTS_START,
    ROBO_SERVER_MESSAGE_TTS_END,
    ROBO_SERVER_MESSAGE_ERROR,
    ROBO_SERVER_MESSAGE_REMINDER_FIRE,
    ROBO_SERVER_MESSAGE_REMINDER_SYNC,
    ROBO_SERVER_MESSAGE_TIMER_START,
    ROBO_SERVER_MESSAGE_CLASS_ALERT,
    ROBO_SERVER_MESSAGE_DISPLAY,
    ROBO_SERVER_MESSAGE_SPEAK,
    ROBO_SERVER_MESSAGE_OTA_AVAILABLE,
} robo_server_message_type_t;

typedef struct {
    char id[66];
    char text[ROBO_UI_TEXT_MAX];
    char due_at[40];
    char rrule[128];
} robo_reminder_entry_t;

typedef struct {
    char version[40];
    char url[ROBO_URL_MAX];
    char manifest_url[ROBO_URL_MAX];
    char sha256[65];
    char signature[256];
    int security_version;
    long size;
} robo_ota_info_t;

typedef struct {
    robo_server_message_type_t type;
    char state[16];
    char turn_id[65];
    char code[40];
    char message[ROBO_UI_TEXT_MAX];
    char text[512];
    char reminder_id[66];
    char reminder_text[ROBO_UI_TEXT_MAX];
    char due_at[40];
    char fired_at[40];
    char rrule[128];
    char display_kind[24];
    char title[128];
    char body[256];
    int duration_seconds;
    char timer_id[66];
    char timer_label[128];
    int sample_rate;
    char codec[16];
    char class_id[66];
    char class_title[128];
    char starts_at[40];
    char room[64];
    char subject[96];
    int minutes_until;
    robo_reminder_entry_t reminders[ROBO_MAX_REMINDERS];
    size_t reminder_count;
    robo_ota_info_t ota;
} robo_server_message_t;

esp_err_t robo_protocol_parse(const char *json, size_t length, robo_server_message_t *out);
bool robo_protocol_parse_iso8601(const char *value, time_t *out);

size_t robo_protocol_build_hello(
    char *out,
    size_t out_len,
    const char *device_id,
    const char *token,
    const char *firmware_version,
    const char *locale
);
size_t robo_protocol_build_audio_start(
    char *out,
    size_t out_len,
    const char *turn_id,
    const char *codec,
    int sample_rate
);
size_t robo_protocol_build_audio_end(char *out, size_t out_len, const char *turn_id);
size_t robo_protocol_build_heartbeat(char *out, size_t out_len);
size_t robo_protocol_build_button(
    char *out,
    size_t out_len,
    const char *name,
    const char *state
);
size_t robo_protocol_build_status(
    char *out,
    size_t out_len,
    int wifi_rssi,
    int64_t uptime_ms,
    int battery_percent
);
