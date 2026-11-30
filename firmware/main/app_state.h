#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum {
    ROBO_PHASE_BOOT = 0,
    ROBO_PHASE_PROVISIONING,
    ROBO_PHASE_CONNECTING,
    ROBO_PHASE_IDLE,
    ROBO_PHASE_LISTENING,
    ROBO_PHASE_THINKING,
    ROBO_PHASE_SPEAKING,
    ROBO_PHASE_ERROR,
    ROBO_PHASE_OFFLINE,
} robo_phase_t;

typedef struct {
    robo_phase_t phase;
    bool wifi_connected;
    bool ws_connected;
    bool authenticated;
    bool muted;
    char turn_id[65];
    char detail[128];
    int64_t changed_at_ms;
} robo_snapshot_t;

typedef void (*robo_state_listener_t)(void *context);

esp_err_t app_state_init(void);
void app_state_get(robo_snapshot_t *out);
robo_phase_t app_state_phase(void);
void app_state_set_phase(robo_phase_t phase, const char *detail);
void app_state_set_wifi_connected(bool connected);
void app_state_set_ws_connected(bool connected);
void app_state_set_authenticated(bool authenticated);
void app_state_set_muted(bool muted);
bool app_state_muted(void);
void app_state_begin_turn(const char *turn_id);
void app_state_end_turn(void);
bool app_state_turn_active(void);
void app_state_copy_turn_id(char *out, size_t out_len);
void app_state_add_listener(robo_state_listener_t listener, void *context);
void app_state_notify(void);
const char *app_state_phase_name(robo_phase_t phase);
