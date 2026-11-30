#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "esp_err.h"
#include "protocol.h"

esp_err_t reminders_init(void);
void reminders_replace(const robo_reminder_entry_t *entries, size_t count);
void reminders_on_fire(const robo_server_message_t *message);
esp_err_t reminders_start_timer(const char *timer_id, int seconds, const char *label);
bool reminders_toggle_study(void);
void reminders_acknowledge(void);
bool reminders_alarm_active(void);
