#include "wifi_manager.h"

#include <string.h>

#include "app_state.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_RECONNECT_MIN_MS 1000
#define WIFI_RECONNECT_MAX_MS 30000

static const char *TAG = "wifi";

static EventGroupHandle_t s_events;
static esp_timer_handle_t s_reconnect_timer;
static bool s_started;
static bool s_connected;
static uint32_t s_reconnect_delay_ms = WIFI_RECONNECT_MIN_MS;

static void schedule_reconnect(void)
{
    if (!s_started || s_connected || app_state_phase() == ROBO_PHASE_PROVISIONING) {
        return;
    }

    if (esp_timer_is_active(s_reconnect_timer)) {
        return;
    }

    esp_timer_start_once(s_reconnect_timer, (uint64_t)s_reconnect_delay_ms * 1000);
    s_reconnect_delay_ms *= 2;
    if (s_reconnect_delay_ms > WIFI_RECONNECT_MAX_MS) {
        s_reconnect_delay_ms = WIFI_RECONNECT_MAX_MS;
    }
}

static void reconnect_timer_cb(void *arg)
{
    (void)arg;
    if (!s_connected && s_started && esp_wifi_connect() != ESP_OK) {
        schedule_reconnect();
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
        return;
    }

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_CONNECTED) {
        s_connected = true;
        s_reconnect_delay_ms = WIFI_RECONNECT_MIN_MS;
        app_state_set_wifi_connected(true);
        xEventGroupSetBits(s_events, WIFI_CONNECTED_BIT);
        return;
    }

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = event_data;
        s_connected = false;
        xEventGroupClearBits(s_events, WIFI_CONNECTED_BIT);
        app_state_set_wifi_connected(false);

        if (event != NULL) {
            ESP_LOGW(TAG, "disconnected reason=%d", event->reason);
        }

        if (app_state_phase() != ROBO_PHASE_PROVISIONING) {
            app_state_set_phase(ROBO_PHASE_OFFLINE, "wifi disconnected");
        }

        schedule_reconnect();
        return;
    }

    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        s_connected = true;
        s_reconnect_delay_ms = WIFI_RECONNECT_MIN_MS;
        app_state_set_wifi_connected(true);
        xEventGroupSetBits(s_events, WIFI_CONNECTED_BIT);

        robo_phase_t phase = app_state_phase();
        if (phase == ROBO_PHASE_OFFLINE || phase == ROBO_PHASE_BOOT) {
            app_state_set_phase(ROBO_PHASE_CONNECTING, "wifi connected");
        }
    }
}

esp_err_t wifi_manager_init(void)
{
    if (s_events != NULL) {
        return ESP_OK;
    }

    s_events = xEventGroupCreate();
    if (s_events == NULL) {
        return ESP_ERR_NO_MEM;
    }

    ESP_ERROR_CHECK(esp_netif_init());

    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (station == NULL) {
        station = esp_netif_create_default_wifi_sta();
        if (station == NULL) {
            return ESP_FAIL;
        }
    }

    const esp_timer_create_args_t timer_args = {
        .callback = reconnect_timer_cb,
        .name = "wifi_reconnect",
    };
    err = esp_timer_create(&timer_args, &s_reconnect_timer);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL);
    if (err != ESP_OK) {
        return err;
    }

    return esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL);
}

esp_err_t wifi_manager_start(void)
{
    if (s_events == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t err = esp_wifi_init(&init_config);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_wifi_stop();

    err = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_start();
    if (err != ESP_OK && err != ESP_ERR_WIFI_STATE) {
        return err;
    }

    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    s_started = true;
    s_reconnect_delay_ms = WIFI_RECONNECT_MIN_MS;

    err = esp_wifi_connect();
    if (err != ESP_OK && err != ESP_ERR_WIFI_STATE) {
        schedule_reconnect();
    }

    return ESP_OK;
}

bool wifi_manager_is_connected(void)
{
    return s_events != NULL && (xEventGroupGetBits(s_events) & WIFI_CONNECTED_BIT) != 0;
}

esp_err_t wifi_manager_wait_connected(TickType_t timeout)
{
    if (s_events == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (wifi_manager_is_connected()) {
        return ESP_OK;
    }

    EventBits_t bits = xEventGroupWaitBits(s_events, WIFI_CONNECTED_BIT, pdFALSE, pdTRUE, timeout);
    return (bits & WIFI_CONNECTED_BIT) != 0 ? ESP_OK : ESP_ERR_TIMEOUT;
}

int wifi_manager_get_rssi(void)
{
    if (!wifi_manager_is_connected()) {
        return -120;
    }

    wifi_ap_record_t access_point = {0};
    if (esp_wifi_sta_get_ap_info(&access_point) != ESP_OK) {
        return -120;
    }

    if (access_point.rssi > 0) {
        return 0;
    }

    if (access_point.rssi < -120) {
        return -120;
    }

    return access_point.rssi;
}

void wifi_manager_request_reconnect(void)
{
    if (!s_connected && s_started && esp_wifi_connect() != ESP_OK) {
        schedule_reconnect();
    }
}
