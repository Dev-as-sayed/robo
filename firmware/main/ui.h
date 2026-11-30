#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "esp_err.h"
#include "protocol.h"

esp_err_t ui_init(void);
void ui_show_provisioning(
    const char *device_id,
    const char *pop,
    const char *service_name,
    const char *detail
);
void ui_show_home(void);
void ui_set_transcript(const char *text);
void ui_show_message(const char *title, const char *body);
void ui_show_meter(const char *state, int level_percent);
void ui_update_meter(int level_percent);
void ui_show_display(const robo_server_message_t *message);
void ui_show_class_alert(const robo_server_message_t *message);
void ui_show_alarm(const char *title, const char *body);
void ui_show_timer(const char *title, const char *label, int seconds, time_t due_at);
void ui_clear_timer(void);
void ui_show_error(const char *title, const char *body);
void ui_state_changed(void *context);
