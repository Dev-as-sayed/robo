#include "time_sync.h"

#include <stdlib.h>
#include <time.h>

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "time";
static bool s_started;

esp_err_t time_sync_start(void)
{
    if (!s_started) {
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        config.start = true;
        config.renew_servers_after_new_IP = true;
        config.server_from_dhcp = true;

        esp_err_t err = esp_netif_sntp_init(&config);
        if (err != ESP_OK) {
            return err;
        }

        s_started = true;
    }

    setenv("TZ", CONFIG_ROBO_TIMEZONE, 1);
    tzset();

    esp_err_t err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SNTP sync timed out");
    }

    return err;
}

bool time_sync_is_valid(void)
{
    return time(NULL) > 1700000000;
}
