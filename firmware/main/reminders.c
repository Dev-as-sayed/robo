#include "reminders.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app_config.h"
#include "app_state.h"
#include "audio_io.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "ui.h"

#define REMINDER_NAMESPACE "robo_rm"
#define REMINDER_KEY "cache"
#define REMINDER_MAGIC 0x524f424f
#define REMINDER_VERSION 1
#define REMINDER_STALE_SECONDS (12 * 3600)

typedef struct {
    char id[66];
    char text[ROBO_UI_TEXT_MAX];
    int64_t due_epoch;
    char rrule[128];
    uint8_t local;
    uint8_t fired;
} stored_reminder_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
    stored_reminder_t items[ROBO_MAX_REMINDERS];
} reminder_cache_t;

static const char *TAG = "reminders";
static reminder_cache_t s_cache;
static SemaphoreHandle_t s_lock;
static nvs_handle_t s_nvs;
static bool s_nvs_ready;
static volatile bool s_alarm_active;

static bool lock_reminders(void)
{
    return s_lock != NULL && xSemaphoreTake(s_lock, portMAX_DELAY) == pdTRUE;
}

static void unlock_reminders(void)
{
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}

static void save_locked(void)
{
    if (!s_nvs_ready) {
        return;
    }

    esp_err_t err = nvs_set_blob(s_nvs, REMINDER_KEY, &s_cache, sizeof(s_cache));
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "failed to save reminders: %s", esp_err_to_name(err));
    }
}

static void remove_index_locked(size_t index)
{
    if (index >= s_cache.count) {
        return;
    }

    for (size_t move = index; move + 1 < s_cache.count; move++) {
        s_cache.items[move] = s_cache.items[move + 1];
    }

    s_cache.count--;
    memset(&s_cache.items[s_cache.count], 0, sizeof(s_cache.items[0]));
}

static void remove_fired_locked(void)
{
    size_t index = 0;
    while (index < s_cache.count) {
        if (s_cache.items[index].fired) {
            remove_index_locked(index);
        } else {
            index++;
        }
    }
}

static void play_alarm_pattern(void)
{
    audio_io_play_tone(880, 180);
    vTaskDelay(pdMS_TO_TICKS(120));
    audio_io_play_tone(880, 180);
    vTaskDelay(pdMS_TO_TICKS(120));
    audio_io_play_tone(1046, 320);
}

static void trigger_alarm_locked(stored_reminder_t *item)
{
    item->fired = 1;
    s_alarm_active = true;
    save_locked();

    const char *title = item->local ? "Timer" : "Reminder";
    ui_show_alarm(title, item->text);
    play_alarm_pattern();
}

static void reminders_task(void *arg)
{
    (void)arg;

    while (true) {
        time_t now = time(NULL);
        bool locked = false;
        if (now > 1700000000 && !s_alarm_active) {
            locked = lock_reminders();
        }

        if (locked) {
            for (size_t index = 0; index < s_cache.count; index++) {
                stored_reminder_t *item = &s_cache.items[index];
                if (item->fired || item->due_epoch <= 0) {
                    continue;
                }

                if (item->due_epoch <= now) {
                    if (now - item->due_epoch > REMINDER_STALE_SECONDS && !item->local) {
                        item->fired = 1;
                        save_locked();
                        continue;
                    }

                    trigger_alarm_locked(item);
                    break;
                }
            }
        }

        if (locked) {
            unlock_reminders();
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

static void restore_timer_ui(void)
{
    time_t now = time(NULL);
    if (now < 1700000000) {
        return;
    }

    for (size_t index = 0; index < s_cache.count; index++) {
        stored_reminder_t *item = &s_cache.items[index];
        if (item->local && !item->fired && item->due_epoch > now) {
            ui_show_timer(
                item->id[0] != '\0' && strcmp(item->id, "study") == 0 ? "Study timer" : "Timer",
                item->text,
                (int)(item->due_epoch - now),
                0
            );
            return;
        }
    }
}

esp_err_t reminders_init(void)
{
    if (s_lock != NULL) {
        return ESP_OK;
    }

    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memset(&s_cache, 0, sizeof(s_cache));
    s_cache.magic = REMINDER_MAGIC;
    s_cache.version = REMINDER_VERSION;

    if (nvs_open(REMINDER_NAMESPACE, NVS_READWRITE, &s_nvs) == ESP_OK) {
        s_nvs_ready = true;
        size_t length = sizeof(s_cache);
        reminder_cache_t loaded;
        if (nvs_get_blob(s_nvs, REMINDER_KEY, &loaded, &length) == ESP_OK &&
            length == sizeof(loaded) && loaded.magic == REMINDER_MAGIC &&
            loaded.version == REMINDER_VERSION && loaded.count <= ROBO_MAX_REMINDERS) {
            s_cache = loaded;
        } else {
            save_locked();
        }
    }

    restore_timer_ui();

    BaseType_t created = xTaskCreatePinnedToCore(
        reminders_task,
        "reminders",
        6144,
        NULL,
        4,
        NULL,
        0
    );
    if (created != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void reminders_replace(const robo_reminder_entry_t *entries, size_t count)
{
    if (!lock_reminders()) {
        return;
    }

    size_t write_index = 0;
    for (size_t index = 0; index < s_cache.count; index++) {
        if (s_cache.items[index].local) {
            if (write_index != index) {
                s_cache.items[write_index] = s_cache.items[index];
            }
            write_index++;
        }
    }
    s_cache.count = write_index;

    if (entries != NULL) {
        for (size_t index = 0; index < count && s_cache.count < ROBO_MAX_REMINDERS; index++) {
            time_t due = 0;
            if (!robo_protocol_parse_iso8601(entries[index].due_at, &due)) {
                continue;
            }

            if (due < time(NULL) - 300) {
                continue;
            }

            stored_reminder_t *item = &s_cache.items[s_cache.count];
            memset(item, 0, sizeof(*item));
            strlcpy(item->id, entries[index].id, sizeof(item->id));
            strlcpy(item->text, entries[index].text, sizeof(item->text));
            strlcpy(item->rrule, entries[index].rrule, sizeof(item->rrule));
            item->due_epoch = (int64_t)due;
            item->local = 0;
            item->fired = 0;
            s_cache.count++;
        }
    }

    save_locked();
    unlock_reminders();
}

void reminders_on_fire(const robo_server_message_t *message)
{
    if (message == NULL || !lock_reminders()) {
        return;
    }

    time_t due = 0;
    if (!robo_protocol_parse_iso8601(message->due_at, &due)) {
        due = time(NULL);
    }

    stored_reminder_t *target = NULL;
    for (size_t index = 0; index < s_cache.count; index++) {
        if (strcmp(s_cache.items[index].id, message->reminder_id) == 0) {
            target = &s_cache.items[index];
            break;
        }
    }

    if (target == NULL && s_cache.count < ROBO_MAX_REMINDERS) {
        target = &s_cache.items[s_cache.count];
        memset(target, 0, sizeof(*target));
        strlcpy(target->id, message->reminder_id, sizeof(target->id));
        s_cache.count++;
    }

    if (target != NULL) {
        strlcpy(target->text, message->reminder_text, sizeof(target->text));
        strlcpy(target->rrule, message->rrule, sizeof(target->rrule));
        target->due_epoch = (int64_t)due;
        target->local = 0;
        target->fired = 0;

        if (!s_alarm_active) {
            trigger_alarm_locked(target);
        } else {
            save_locked();
        }
    }

    unlock_reminders();
}

esp_err_t reminders_start_timer(const char *timer_id, int seconds, const char *label)
{
    if (seconds <= 0 || seconds > 24 * 3600 || time(NULL) < 1700000000) {
        return ESP_ERR_INVALID_ARG;
    }

    char id[66];
    if (timer_id != NULL && timer_id[0] != '\0') {
        strlcpy(id, timer_id, sizeof(id));
    } else {
        snprintf(id, sizeof(id), "timer-%08x", (unsigned)esp_random());
    }

    if (!lock_reminders()) {
        return ESP_ERR_INVALID_STATE;
    }

    stored_reminder_t *target = NULL;
    for (size_t index = 0; index < s_cache.count; index++) {
        if (strcmp(s_cache.items[index].id, id) == 0) {
            target = &s_cache.items[index];
            break;
        }
    }

    if (target == NULL && s_cache.count < ROBO_MAX_REMINDERS) {
        target = &s_cache.items[s_cache.count];
        memset(target, 0, sizeof(*target));
        s_cache.count++;
    }

    if (target == NULL) {
        unlock_reminders();
        return ESP_ERR_NO_MEM;
    }

    strlcpy(target->id, id, sizeof(target->id));
    strlcpy(target->text, label != NULL ? label : "Timer", sizeof(target->text));
    target->rrule[0] = '\0';
    target->due_epoch = (int64_t)time(NULL) + seconds;
    target->local = 1;
    target->fired = 0;

    save_locked();
    unlock_reminders();

    ui_show_timer("Timer", label != NULL ? label : "Timer", seconds, 0);
    return ESP_OK;
}

bool reminders_toggle_study(void)
{
    if (!lock_reminders()) {
        return false;
    }

    for (size_t index = 0; index < s_cache.count; index++) {
        if (strcmp(s_cache.items[index].id, "study") == 0 && !s_cache.items[index].fired) {
            remove_index_locked(index);
            save_locked();
            unlock_reminders();
            ui_clear_timer();
            return false;
        }
    }

    if (s_cache.count >= ROBO_MAX_REMINDERS || time(NULL) < 1700000000) {
        unlock_reminders();
        return false;
    }

    stored_reminder_t *item = &s_cache.items[s_cache.count];
    memset(item, 0, sizeof(*item));
    strlcpy(item->id, "study", sizeof(item->id));
    strlcpy(item->text, "Study session", sizeof(item->text));
    item->due_epoch = (int64_t)time(NULL) + ROBO_STUDY_SECONDS;
    item->local = 1;
    s_cache.count++;

    save_locked();
    unlock_reminders();

    ui_show_timer("Study timer", "Focus for 25 minutes", ROBO_STUDY_SECONDS, 0);
    return true;
}

void reminders_acknowledge(void)
{
    if (!s_alarm_active || !lock_reminders()) {
        return;
    }

    s_alarm_active = false;
    remove_fired_locked();
    save_locked();
    unlock_reminders();
    ui_show_home();
}

bool reminders_alarm_active(void)
{
    return s_alarm_active;
}
