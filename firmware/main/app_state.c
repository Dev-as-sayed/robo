#include "app_state.h"

#include <string.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define ROBO_MAX_STATE_LISTENERS 12

typedef struct {
    robo_state_listener_t listener;
    void *context;
} state_listener_t;

static SemaphoreHandle_t s_lock;
static robo_snapshot_t s_state;
static state_listener_t s_listeners[ROBO_MAX_STATE_LISTENERS];
static size_t s_listener_count;

static void lock_state(void)
{
    if (s_lock != NULL) {
        xSemaphoreTakeRecursive(s_lock, portMAX_DELAY);
    }
}

static void unlock_state(void)
{
    if (s_lock != NULL) {
        xSemaphoreGiveRecursive(s_lock);
    }
}

static void set_detail_locked(const char *detail)
{
    if (detail == NULL) {
        s_state.detail[0] = '\0';
        return;
    }

    strlcpy(s_state.detail, detail, sizeof(s_state.detail));
}

esp_err_t app_state_init(void)
{
    if (s_lock != NULL) {
        return ESP_OK;
    }

    s_lock = xSemaphoreCreateRecursiveMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memset(&s_state, 0, sizeof(s_state));
    s_state.phase = ROBO_PHASE_BOOT;
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    return ESP_OK;
}

void app_state_get(robo_snapshot_t *out)
{
    if (out == NULL) {
        return;
    }

    lock_state();
    *out = s_state;
    unlock_state();
}

robo_phase_t app_state_phase(void)
{
    robo_phase_t phase;
    lock_state();
    phase = s_state.phase;
    unlock_state();
    return phase;
}

void app_state_set_phase(robo_phase_t phase, const char *detail)
{
    lock_state();
    s_state.phase = phase;
    set_detail_locked(detail);
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

void app_state_set_wifi_connected(bool connected)
{
    lock_state();
    s_state.wifi_connected = connected;
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

void app_state_set_ws_connected(bool connected)
{
    lock_state();
    s_state.ws_connected = connected;
    if (!connected) {
        s_state.authenticated = false;
    }
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

void app_state_set_authenticated(bool authenticated)
{
    lock_state();
    s_state.authenticated = authenticated;
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

void app_state_set_muted(bool muted)
{
    lock_state();
    s_state.muted = muted;
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

bool app_state_muted(void)
{
    bool muted;
    lock_state();
    muted = s_state.muted;
    unlock_state();
    return muted;
}

void app_state_begin_turn(const char *turn_id)
{
    lock_state();
    if (turn_id != NULL) {
        strlcpy(s_state.turn_id, turn_id, sizeof(s_state.turn_id));
    } else {
        s_state.turn_id[0] = '\0';
    }
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

void app_state_end_turn(void)
{
    lock_state();
    s_state.turn_id[0] = '\0';
    s_state.changed_at_ms = esp_timer_get_time() / 1000;
    unlock_state();
    app_state_notify();
}

bool app_state_turn_active(void)
{
    bool active;
    lock_state();
    active = s_state.turn_id[0] != '\0';
    unlock_state();
    return active;
}

void app_state_copy_turn_id(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    lock_state();
    strlcpy(out, s_state.turn_id, out_len);
    unlock_state();
}

void app_state_add_listener(robo_state_listener_t listener, void *context)
{
    if (listener == NULL) {
        return;
    }

    lock_state();
    if (s_listener_count < ROBO_MAX_STATE_LISTENERS) {
        s_listeners[s_listener_count].listener = listener;
        s_listeners[s_listener_count].context = context;
        s_listener_count++;
    }
    unlock_state();
}

void app_state_notify(void)
{
    state_listener_t copy[ROBO_MAX_STATE_LISTENERS];
    size_t count;

    lock_state();
    count = s_listener_count;
    memcpy(copy, s_listeners, sizeof(copy[0]) * count);
    unlock_state();

    for (size_t index = 0; index < count; index++) {
        copy[index].listener(copy[index].context);
    }
}

const char *app_state_phase_name(robo_phase_t phase)
{
    switch (phase) {
        case ROBO_PHASE_BOOT:
            return "boot";
        case ROBO_PHASE_PROVISIONING:
            return "provisioning";
        case ROBO_PHASE_CONNECTING:
            return "connecting";
        case ROBO_PHASE_IDLE:
            return "idle";
        case ROBO_PHASE_LISTENING:
            return "listening";
        case ROBO_PHASE_THINKING:
            return "thinking";
        case ROBO_PHASE_SPEAKING:
            return "speaking";
        case ROBO_PHASE_ERROR:
            return "error";
        case ROBO_PHASE_OFFLINE:
            return "offline";
    }

    return "unknown";
}
