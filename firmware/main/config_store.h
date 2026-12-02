#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t config_store_init(void);
bool config_store_get_string(const char *key, char *out, size_t out_len);
esp_err_t config_store_set_string(const char *key, const char *value);
esp_err_t config_store_erase_key(const char *key);
esp_err_t config_store_get_u8(const char *key, uint8_t *out);
esp_err_t config_store_set_u8(const char *key, uint8_t value);
esp_err_t config_store_get_u32(const char *key, uint32_t *out);
esp_err_t config_store_set_u32(const char *key, uint32_t value);

void config_store_get_device_id(char *out, size_t out_len);
esp_err_t config_store_set_device_id(const char *device_id);
bool config_store_get_token(char *out, size_t out_len);
esp_err_t config_store_set_token(const char *token);
bool config_store_has_token(void);
bool config_store_has_wifi_credentials(void);
esp_err_t config_store_set_wifi_credentials(const char *ssid, const char *password);
bool config_store_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t password_len);
void config_store_get_server_url(char *out, size_t out_len);
esp_err_t config_store_set_server_url(const char *url);
void config_store_get_locale(char *out, size_t out_len);
esp_err_t config_store_set_locale(const char *locale);
void config_store_get_ota_manifest_url(char *out, size_t out_len);
esp_err_t config_store_set_ota_manifest_url(const char *url);
uint32_t config_store_get_ota_security_version(void);
esp_err_t config_store_set_ota_security_version(uint32_t version);
esp_err_t config_store_factory_reset(void);
