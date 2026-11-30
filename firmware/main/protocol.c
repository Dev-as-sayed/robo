#include "protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

static bool object_string(const cJSON *object, const char *key, char *out, size_t out_len)
{
    if (object == NULL || key == NULL || out == NULL || out_len == 0) {
        return false;
    }

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }

    strlcpy(out, item->valuestring, out_len);
    return true;
}

static bool object_int(const cJSON *object, const char *key, int *out)
{
    if (object == NULL || key == NULL || out == NULL) {
        return false;
    }

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(item)) {
        return false;
    }

    *out = item->valueint;
    return true;
}

static bool object_long(const cJSON *object, const char *key, long *out)
{
    if (object == NULL || key == NULL || out == NULL) {
        return false;
    }

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(item)) {
        return false;
    }

    *out = (long)item->valuedouble;
    return true;
}

static void string_or_empty(const cJSON *object, const char *key, char *out, size_t out_len)
{
    if (!object_string(object, key, out, out_len)) {
        out[0] = '\0';
    }
}

static const cJSON *fields_object(const cJSON *root)
{
    const cJSON *fields = cJSON_GetObjectItemCaseSensitive(root, "fields");
    if (cJSON_IsObject(fields)) {
        return fields;
    }

    return root;
}

static void parse_display(const cJSON *root, robo_server_message_t *out)
{
    const cJSON *fields = fields_object(root);

    object_string(root, "kind", out->display_kind, sizeof(out->display_kind));
    if (out->display_kind[0] == '\0') {
        object_string(root, "screen", out->display_kind, sizeof(out->display_kind));
    }
    if (out->display_kind[0] == '\0') {
        object_string(fields, "kind", out->display_kind, sizeof(out->display_kind));
    }

    string_or_empty(root, "title", out->title, sizeof(out->title));
    if (out->title[0] == '\0') {
        object_string(fields, "title", out->title, sizeof(out->title));
    }

    string_or_empty(root, "body", out->body, sizeof(out->body));
    if (out->body[0] == '\0') {
        object_string(fields, "body", out->body, sizeof(out->body));
    }

    object_int(root, "durationSeconds", &out->duration_seconds);
    if (out->duration_seconds == 0) {
        object_int(fields, "durationSeconds", &out->duration_seconds);
    }

    object_string(root, "dueAt", out->due_at, sizeof(out->due_at));
    if (out->due_at[0] == '\0') {
        object_string(fields, "dueAt", out->due_at, sizeof(out->due_at));
    }
}

static void parse_reminder_sync(const cJSON *root, robo_server_message_t *out)
{
    const cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "reminders");
    if (!cJSON_IsArray(items)) {
        items = cJSON_GetObjectItemCaseSensitive(root, "items");
    }
    if (!cJSON_IsArray(items)) {
        return;
    }

    const cJSON *entry = NULL;
    cJSON_ArrayForEach(entry, items) {
        if (out->reminder_count >= ROBO_MAX_REMINDERS) {
            break;
        }

        robo_reminder_entry_t *target = &out->reminders[out->reminder_count];
        memset(target, 0, sizeof(*target));

        if (!object_string(entry, "reminderId", target->id, sizeof(target->id))) {
            object_string(entry, "id", target->id, sizeof(target->id));
        }
        string_or_empty(entry, "text", target->text, sizeof(target->text));
        object_string(entry, "dueAt", target->due_at, sizeof(target->due_at));
        string_or_empty(entry, "rrule", target->rrule, sizeof(target->rrule));

        if (target->due_at[0] != '\0') {
            out->reminder_count++;
        }
    }
}

esp_err_t robo_protocol_parse(const char *json, size_t length, robo_server_message_t *out)
{
    if (json == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char *copy = malloc(length + 1);
    if (copy == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memcpy(copy, json, length);
    copy[length] = '\0';

    cJSON *root = cJSON_Parse(copy);
    free(copy);

    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    memset(out, 0, sizeof(*out));

    char type[40] = {0};
    if (!object_string(root, "type", type, sizeof(type))) {
        cJSON_Delete(root);
        return ESP_ERR_INVALID_ARG;
    }

    if (strcmp(type, "state") == 0) {
        out->type = ROBO_SERVER_MESSAGE_STATE;
        object_string(root, "state", out->state, sizeof(out->state));
        string_or_empty(root, "turnId", out->turn_id, sizeof(out->turn_id));
    } else if (strcmp(type, "transcript") == 0) {
        out->type = ROBO_SERVER_MESSAGE_TRANSCRIPT;
        string_or_empty(root, "turnId", out->turn_id, sizeof(out->turn_id));
        string_or_empty(root, "text", out->text, sizeof(out->text));
    } else if (strcmp(type, "tts.start") == 0) {
        out->type = ROBO_SERVER_MESSAGE_TTS_START;
        string_or_empty(root, "turnId", out->turn_id, sizeof(out->turn_id));
        string_or_empty(root, "codec", out->codec, sizeof(out->codec));
        object_int(root, "sampleRate", &out->sample_rate);
    } else if (strcmp(type, "tts.end") == 0) {
        out->type = ROBO_SERVER_MESSAGE_TTS_END;
        string_or_empty(root, "turnId", out->turn_id, sizeof(out->turn_id));
    } else if (strcmp(type, "error") == 0) {
        out->type = ROBO_SERVER_MESSAGE_ERROR;
        object_string(root, "code", out->code, sizeof(out->code));
        string_or_empty(root, "message", out->message, sizeof(out->message));
        string_or_empty(root, "turnId", out->turn_id, sizeof(out->turn_id));
    } else if (strcmp(type, "reminder.fire") == 0) {
        out->type = ROBO_SERVER_MESSAGE_REMINDER_FIRE;
        object_string(root, "reminderId", out->reminder_id, sizeof(out->reminder_id));
        string_or_empty(root, "text", out->reminder_text, sizeof(out->reminder_text));
        object_string(root, "dueAt", out->due_at, sizeof(out->due_at));
        object_string(root, "firedAt", out->fired_at, sizeof(out->fired_at));
        string_or_empty(root, "rrule", out->rrule, sizeof(out->rrule));
    } else if (strcmp(type, "reminder.sync") == 0) {
        out->type = ROBO_SERVER_MESSAGE_REMINDER_SYNC;
        parse_reminder_sync(root, out);
    } else if (strcmp(type, "timer.start") == 0) {
        out->type = ROBO_SERVER_MESSAGE_TIMER_START;
        object_string(root, "timerId", out->timer_id, sizeof(out->timer_id));
        object_int(root, "seconds", &out->duration_seconds);
        string_or_empty(root, "label", out->timer_label, sizeof(out->timer_label));
    } else if (strcmp(type, "class.alert") == 0) {
        out->type = ROBO_SERVER_MESSAGE_CLASS_ALERT;
        object_string(root, "scheduleId", out->class_id, sizeof(out->class_id));
        string_or_empty(root, "title", out->class_title, sizeof(out->class_title));
        object_string(root, "startsAt", out->starts_at, sizeof(out->starts_at));
        string_or_empty(root, "room", out->room, sizeof(out->room));
        string_or_empty(root, "subject", out->subject, sizeof(out->subject));
        object_int(root, "minutesUntil", &out->minutes_until);
    } else if (strcmp(type, "display") == 0 || strcmp(type, "display.update") == 0) {
        out->type = ROBO_SERVER_MESSAGE_DISPLAY;
        parse_display(root, out);
    } else if (strcmp(type, "speak") == 0) {
        out->type = ROBO_SERVER_MESSAGE_SPEAK;
        string_or_empty(root, "text", out->text, sizeof(out->text));
    } else if (strcmp(type, "ota.available") == 0) {
        out->type = ROBO_SERVER_MESSAGE_OTA_AVAILABLE;
        object_string(root, "version", out->ota.version, sizeof(out->ota.version));
        object_string(root, "url", out->ota.url, sizeof(out->ota.url));
        object_string(root, "sha256", out->ota.sha256, sizeof(out->ota.sha256));
        object_string(root, "signature", out->ota.signature, sizeof(out->ota.signature));
        object_string(root, "manifestUrl", out->ota.manifest_url, sizeof(out->ota.manifest_url));
        object_int(root, "securityVersion", &out->ota.security_version);
        object_long(root, "size", &out->ota.size);
    } else if (strcmp(type, "ack") == 0) {
        out->type = ROBO_SERVER_MESSAGE_UNKNOWN;
    } else {
        out->type = ROBO_SERVER_MESSAGE_UNKNOWN;
    }

    cJSON_Delete(root);
    return ESP_OK;
}

static int64_t days_from_civil(int year, unsigned month, unsigned day)
{
    year -= month <= 2;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned year_of_era = (unsigned)(year - era * 400);
    const unsigned day_of_year = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const unsigned day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return (int64_t)era * 146097 + (int64_t)day_of_era - 719468;
}

bool robo_protocol_parse_iso8601(const char *value, time_t *out)
{
    if (value == NULL || out == NULL) {
        return false;
    }

    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;

    if (sscanf(value, "%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6) {
        return false;
    }

    if (month < 1 || month > 12 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 ||
        minute > 59 || second < 0 || second > 60) {
        return false;
    }

    int offset_seconds = 0;
    const char *suffix = strchr(value, 'Z');
    if (suffix == NULL) {
        suffix = strchr(value, 'z');
    }

    if (suffix == NULL) {
        const char *sign = strrchr(value, '+');
        const char *minus = strrchr(value, '-');
        if (minus != NULL && minus > value + 10) {
            sign = minus;
        }

        if (sign != NULL) {
            int offset_hour = 0;
            int offset_minute = 0;
            if (sscanf(sign + 1, "%2d:%2d", &offset_hour, &offset_minute) == 2) {
                offset_seconds = offset_hour * 3600 + offset_minute * 60;
                if (sign == minus) {
                    offset_seconds = -offset_seconds;
                }
            }
        }
    }

    const int64_t days = days_from_civil(year, (unsigned)month, (unsigned)day);
    int64_t seconds = days * 86400 + hour * 3600 + minute * 60 + second - offset_seconds;
    *out = (time_t)seconds;
    return true;
}

static size_t finish_json(char *out, size_t out_len, int written)
{
    if (written <= 0 || (size_t)written >= out_len) {
        return 0;
    }

    return (size_t)written;
}

size_t robo_protocol_build_hello(
    char *out,
    size_t out_len,
    const char *device_id,
    const char *token,
    const char *firmware_version,
    const char *locale
)
{
    int written = snprintf(
        out,
        out_len,
        "{\"type\":\"hello\",\"protocolVersion\":%d,\"deviceId\":\"%s\",\"token\":\"%s\","
        "\"firmwareVersion\":\"%s\",\"locale\":\"%s\"}",
        ROBO_PROTOCOL_VERSION,
        device_id,
        token,
        firmware_version,
        locale
    );
    return finish_json(out, out_len, written);
}

size_t robo_protocol_build_audio_start(
    char *out,
    size_t out_len,
    const char *turn_id,
    const char *codec,
    int sample_rate
)
{
    int written = snprintf(
        out,
        out_len,
        "{\"type\":\"audio.start\",\"turnId\":\"%s\",\"codec\":\"%s\",\"sampleRate\":%d}",
        turn_id,
        codec,
        sample_rate
    );
    return finish_json(out, out_len, written);
}

size_t robo_protocol_build_audio_end(char *out, size_t out_len, const char *turn_id)
{
    int written = snprintf(out, out_len, "{\"type\":\"audio.end\",\"turnId\":\"%s\"}", turn_id);
    return finish_json(out, out_len, written);
}

size_t robo_protocol_build_heartbeat(char *out, size_t out_len)
{
    int written = snprintf(out, out_len, "{\"type\":\"heartbeat\"}");
    return finish_json(out, out_len, written);
}

size_t robo_protocol_build_button(
    char *out,
    size_t out_len,
    const char *name,
    const char *state
)
{
    int written = snprintf(
        out,
        out_len,
        "{\"type\":\"button\",\"name\":\"%s\",\"state\":\"%s\"}",
        name,
        state
    );
    return finish_json(out, out_len, written);
}

size_t robo_protocol_build_status(
    char *out,
    size_t out_len,
    int wifi_rssi,
    int64_t uptime_ms,
    int battery_percent
)
{
    int written;
    if (battery_percent >= 0) {
        written = snprintf(
            out,
            out_len,
            "{\"type\":\"status\",\"wifiRssi\":%d,\"uptimeMs\":%lld,\"battery\":%d}",
            wifi_rssi,
            (long long)uptime_ms,
            battery_percent
        );
    } else {
        written = snprintf(
            out,
            out_len,
            "{\"type\":\"status\",\"wifiRssi\":%d,\"uptimeMs\":%lld}",
            wifi_rssi,
            (long long)uptime_ms
        );
    }

    return finish_json(out, out_len, written);
}
