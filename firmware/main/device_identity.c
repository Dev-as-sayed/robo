#include "device_identity.h"

#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "config_store.h"
#include "esp_app_desc.h"
#include "esp_mac.h"

static char s_device_id[ROBO_ID_MAX];
static char s_short_id[8];
static char s_firmware_version[64];

esp_err_t device_identity_init(void)
{
    config_store_get_device_id(s_device_id, sizeof(s_device_id));

    if (s_device_id[0] == '\0') {
        uint8_t mac[6] = {0};
        esp_err_t err = esp_read_mac(mac, ESP_MAC_WIFI_STA);
        if (err != ESP_OK) {
            return err;
        }

        snprintf(
            s_device_id,
            sizeof(s_device_id),
            "robo-%02x%02x%02x%02x%02x%02x",
            mac[0],
            mac[1],
            mac[2],
            mac[3],
            mac[4],
            mac[5]
        );

        err = config_store_set_device_id(s_device_id);
        if (err != ESP_OK) {
            return err;
        }
    }

    const char *suffix = s_device_id;
    size_t length = strlen(s_device_id);
    if (length > 4) {
        suffix = s_device_id + length - 4;
    }
    strlcpy(s_short_id, suffix, sizeof(s_short_id));

    const esp_app_desc_t *description = esp_app_get_description();
    const char *version = description != NULL ? description->version : "0.1.0";
    if (version[0] == '\0') {
        version = "0.1.0";
    }
    strlcpy(s_firmware_version, version, sizeof(s_firmware_version));

    return ESP_OK;
}

const char *device_identity_id(void)
{
    return s_device_id;
}

const char *device_identity_short_id(void)
{
    return s_short_id;
}

const char *device_identity_firmware_version(void)
{
    return s_firmware_version;
}
