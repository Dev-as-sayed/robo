#include "config_store.h"

#include <string.h>

#include "app_config.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define ROBO_NVS_NAMESPACE "robo"
#define KEY_DEVICE_ID "device_id"
#define KEY_TOKEN "token"
#define KEY_SERVER_URL "server_url"
#define KEY_LOCALE "locale"
#define KEY_VOLUME "volume"
#define KEY_OTA_SECURITY "ota_security"
#define KEY_OTA_URL "ota_url"
#define KEY_WIFI_SSID "wifi_ssid"
#define KEY_WIFI_PASS "wifi_pass"
#define KEY_DEV_TOKEN_SEEDED "dev_seed"

static nvs_handle_t s_handle;
static bool s_ready;

esp_err_t config_store_init(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    if (err != ESP_OK) {
        return err;
    }

    err = nvs_open(ROBO_NVS_NAMESPACE, NVS_READWRITE, &s_handle);
    if (err != ESP_OK) {
        return err;
    }

    s_ready = true;

    const char *dev_token = CONFIG_ROBO_DEVICE_TOKEN;
    size_t dev_token_len = strlen(dev_token);
    uint8_t seeded = 0;
    if (dev_token_len > 0 &&
        config_store_get_u8(KEY_DEV_TOKEN_SEEDED, &seeded) != ESP_OK) {
        if (dev_token_len >= 16 && dev_token_len <= ROBO_TOKEN_MAX) {
            if (!config_store_has_token()) {
                esp_err_t token_err = config_store_set_token(dev_token);
                if (token_err != ESP_OK) {
                    ESP_LOGW("config", "cannot seed development token: %s", esp_err_to_name(token_err));
                    return ESP_OK;
                }
            }
            config_store_set_u8(KEY_DEV_TOKEN_SEEDED, 1);
        } else {
            ESP_LOGW("config", "ignoring development token with invalid length");
        }
    }

    return ESP_OK;
}

bool config_store_get_string(const char *key, char *out, size_t out_len)
{
    if (!s_ready || key == NULL || out == NULL || out_len == 0) {
        return false;
    }

    size_t required = out_len;
    esp_err_t err = nvs_get_str(s_handle, key, out, &required);
    if (err != ESP_OK) {
        out[0] = '\0';
        return false;
    }

    return true;
}

esp_err_t config_store_set_string(const char *key, const char *value)
{
    if (!s_ready || key == NULL || value == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = nvs_set_str(s_handle, key, value);
    if (err != ESP_OK) {
        return err;
    }

    return nvs_commit(s_handle);
}

esp_err_t config_store_erase_key(const char *key)
{
    if (!s_ready || key == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = nvs_erase_key(s_handle, key);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        return err;
    }

    return nvs_commit(s_handle);
}

esp_err_t config_store_get_u8(const char *key, uint8_t *out)
{
    if (!s_ready || key == NULL || out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return nvs_get_u8(s_handle, key, out);
}

esp_err_t config_store_set_u8(const char *key, uint8_t value)
{
    if (!s_ready || key == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = nvs_set_u8(s_handle, key, value);
    if (err != ESP_OK) {
        return err;
    }

    return nvs_commit(s_handle);
}

esp_err_t config_store_get_u32(const char *key, uint32_t *out)
{
    if (!s_ready || key == NULL || out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return nvs_get_u32(s_handle, key, out);
}

esp_err_t config_store_set_u32(const char *key, uint32_t value)
{
    if (!s_ready || key == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = nvs_set_u32(s_handle, key, value);
    if (err != ESP_OK) {
        return err;
    }

    return nvs_commit(s_handle);
}

void config_store_get_device_id(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    if (!config_store_get_string(KEY_DEVICE_ID, out, out_len)) {
        out[0] = '\0';
    }
}

esp_err_t config_store_set_device_id(const char *device_id)
{
    return config_store_set_string(KEY_DEVICE_ID, device_id);
}

bool config_store_get_token(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return false;
    }

    if (!config_store_get_string(KEY_TOKEN, out, out_len)) {
        return false;
    }

    return out[0] != '\0';
}

esp_err_t config_store_set_token(const char *token)
{
    if (token == NULL || token[0] == '\0') {
        return config_store_erase_key(KEY_TOKEN);
    }

    return config_store_set_string(KEY_TOKEN, token);
}

bool config_store_has_token(void)
{
    char token[ROBO_TOKEN_MAX + 1];
    return config_store_get_token(token, sizeof(token));
}

bool config_store_has_wifi_credentials(void)
{
    char ssid[33];
    return config_store_get_wifi_credentials(ssid, sizeof(ssid), NULL, 0);
}

esp_err_t config_store_set_wifi_credentials(const char *ssid, const char *password)
{
    if (ssid == NULL || ssid[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = config_store_set_string(KEY_WIFI_SSID, ssid);
    if (err != ESP_OK) {
        return err;
    }

    return config_store_set_string(KEY_WIFI_PASS, password != NULL ? password : "");
}

bool config_store_get_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t password_len)
{
    if (ssid == NULL || ssid_len == 0) {
        return false;
    }

    if (!config_store_get_string(KEY_WIFI_SSID, ssid, ssid_len) || ssid[0] == '\0') {
        return false;
    }

    if (password != NULL && password_len > 0) {
        if (!config_store_get_string(KEY_WIFI_PASS, password, password_len)) {
            password[0] = '\0';
        }
    }

    return true;
}

void config_store_get_server_url(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    if (!config_store_get_string(KEY_SERVER_URL, out, out_len) || out[0] == '\0') {
        strlcpy(out, CONFIG_ROBO_SERVER_URL, out_len);
    }
}

esp_err_t config_store_set_server_url(const char *url)
{
    if (url == NULL || url[0] == '\0') {
        return config_store_erase_key(KEY_SERVER_URL);
    }

    return config_store_set_string(KEY_SERVER_URL, url);
}

void config_store_get_locale(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    if (!config_store_get_string(KEY_LOCALE, out, out_len) || out[0] == '\0') {
        strlcpy(out, CONFIG_ROBO_DEFAULT_LOCALE, out_len);
    }
}

esp_err_t config_store_set_locale(const char *locale)
{
    if (locale == NULL || locale[0] == '\0') {
        return config_store_erase_key(KEY_LOCALE);
    }

    return config_store_set_string(KEY_LOCALE, locale);
}

void config_store_get_ota_manifest_url(char *out, size_t out_len)
{
    if (out == NULL || out_len == 0) {
        return;
    }

    if (!config_store_get_string(KEY_OTA_URL, out, out_len) || out[0] == '\0') {
        strlcpy(out, CONFIG_ROBO_OTA_MANIFEST_URL, out_len);
    }
}

esp_err_t config_store_set_ota_manifest_url(const char *url)
{
    if (url == NULL || url[0] == '\0') {
        return config_store_erase_key(KEY_OTA_URL);
    }

    return config_store_set_string(KEY_OTA_URL, url);
}

uint32_t config_store_get_ota_security_version(void)
{
    uint32_t version = 0;
    if (config_store_get_u32(KEY_OTA_SECURITY, &version) != ESP_OK) {
        return 0;
    }

    return version;
}

esp_err_t config_store_set_ota_security_version(uint32_t version)
{
    return config_store_set_u32(KEY_OTA_SECURITY, version);
}

esp_err_t config_store_factory_reset(void)
{
    s_ready = false;
    if (s_handle != 0) {
        nvs_close(s_handle);
        s_handle = 0;
    }

    esp_err_t err = nvs_flash_erase();
    if (err != ESP_OK) {
        return err;
    }

    return nvs_flash_init();
}
