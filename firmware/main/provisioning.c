#include "provisioning.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "app_config.h"
#include "app_state.h"
#include "cJSON.h"
#include "config_store.h"
#include "device_identity.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "ui.h"
#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_ble.h"

#define PROV_ENDPOINT "robo-config"
#define PROV_WIFI_DONE_BIT BIT0
#define PROV_TOKEN_DONE_BIT BIT1

static const char *TAG = "provisioning";
static const char *POP_ALPHABET = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";

static EventGroupHandle_t s_events;
static bool s_active;
static char s_pop[9];
static char s_service_name[32];
static bool s_token_saved;

static bool valid_server_url(const char *url)
{
    if (url == NULL) {
        return false;
    }

    if (strncmp(url, "wss://", 6) == 0) {
        return true;
    }

#if CONFIG_ROBO_ALLOW_INSECURE_WS
    if (strncmp(url, "ws://", 5) == 0) {
        return true;
    }
#endif

    return false;
}

static bool valid_locale(const char *locale)
{
    size_t length = strlen(locale);
    if (length < 2 || length > 10) {
        return false;
    }

    for (size_t index = 0; index < length; index++) {
        char value = locale[index];
        bool ok = (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
                  (value >= '0' && value <= '9') || value == '-' || value == '_';
        if (!ok) {
            return false;
        }
    }

    return true;
}

static esp_err_t respond(uint8_t **outbuf, ssize_t *outlen, const char *json)
{
    size_t length = strlen(json);
    char *response = malloc(length + 1);
    if (response == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memcpy(response, json, length + 1);
    *outbuf = (uint8_t *)response;
    *outlen = (ssize_t)length;
    return ESP_OK;
}

static esp_err_t config_handler(
    uint32_t session_id,
    const uint8_t *inbuf,
    ssize_t inlen,
    uint8_t **outbuf,
    ssize_t *outlen,
    void *priv_data
)
{
    (void)session_id;
    (void)priv_data;

    if (inbuf == NULL || inlen <= 0 || outbuf == NULL || outlen == NULL) {
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"bad request\"}");
    }

    char *json = malloc((size_t)inlen + 1);
    if (json == NULL) {
        return ESP_ERR_NO_MEM;
    }

    memcpy(json, inbuf, (size_t)inlen);
    json[inlen] = '\0';

    cJSON *root = cJSON_Parse(json);
    free(json);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"invalid json\"}");
    }

    const cJSON *token = cJSON_GetObjectItemCaseSensitive(root, "token");
    const cJSON *server_url = cJSON_GetObjectItemCaseSensitive(root, "serverUrl");
    const cJSON *locale = cJSON_GetObjectItemCaseSensitive(root, "locale");
    const cJSON *ota_url = cJSON_GetObjectItemCaseSensitive(root, "otaManifestUrl");

    if (!cJSON_IsString(token) || token->valuestring == NULL || strlen(token->valuestring) < 16 ||
        strlen(token->valuestring) > ROBO_TOKEN_MAX) {
        cJSON_Delete(root);
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"invalid token\"}");
    }

    if (!cJSON_IsString(server_url) || server_url->valuestring == NULL ||
        strlen(server_url->valuestring) >= ROBO_URL_MAX ||
        !valid_server_url(server_url->valuestring)) {
        cJSON_Delete(root);
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"invalid server url\"}");
    }

    if (cJSON_IsString(locale) && locale->valuestring != NULL && !valid_locale(locale->valuestring)) {
        cJSON_Delete(root);
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"invalid locale\"}");
    }

    if (cJSON_IsString(ota_url) && ota_url->valuestring != NULL &&
        (strlen(ota_url->valuestring) >= ROBO_URL_MAX ||
         strncmp(ota_url->valuestring, "https://", 8) != 0)) {
        cJSON_Delete(root);
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"invalid ota url\"}");
    }

    esp_err_t err = config_store_set_token(token->valuestring);
    if (err == ESP_OK) {
        err = config_store_set_server_url(server_url->valuestring);
    }

    if (err == ESP_OK && cJSON_IsString(locale) && locale->valuestring != NULL) {
        err = config_store_set_locale(locale->valuestring);
    }

    if (err == ESP_OK && cJSON_IsString(ota_url) && ota_url->valuestring != NULL) {
        err = config_store_set_ota_manifest_url(ota_url->valuestring);
    }

    cJSON_Delete(root);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "failed to store provisioning data: %s", esp_err_to_name(err));
        return respond(outbuf, outlen, "{\"ok\":false,\"error\":\"storage failed\"}");
    }

    s_token_saved = true;
    xEventGroupSetBits(s_events, PROV_TOKEN_DONE_BIT);
    return respond(outbuf, outlen, "{\"ok\":true}");
}

static void provisioning_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data
)
{
    (void)arg;
    (void)event_base;
    (void)event_data;

    if (event_id == WIFI_PROV_START) {
        ESP_LOGI(TAG, "BLE provisioning started as %s", s_service_name);
    } else if (event_id == WIFI_PROV_CRED_RECV) {
        ui_show_provisioning(device_identity_id(), s_pop, s_service_name, "Saving Wi-Fi...");
    } else if (event_id == WIFI_PROV_CRED_FAIL) {
        ESP_LOGW(TAG, "Wi-Fi credentials rejected");
        ui_show_provisioning(device_identity_id(), s_pop, s_service_name, "Wi-Fi failed, retry");
    } else if (event_id == WIFI_PROV_CRED_SUCCESS) {
        xEventGroupSetBits(s_events, PROV_WIFI_DONE_BIT);
        ui_show_provisioning(device_identity_id(), s_pop, s_service_name, "Connected. Finishing setup...");
    } else if (event_id == WIFI_PROV_END) {
        ESP_LOGI(TAG, "BLE provisioning ended");
    }
}

static void make_pop(void)
{
    for (size_t index = 0; index < 8; index++) {
        s_pop[index] = POP_ALPHABET[esp_random() % (sizeof(POP_ALPHABET) - 1)];
    }
    s_pop[8] = '\0';
}

esp_err_t provisioning_init(void)
{
    if (s_events != NULL) {
        return ESP_OK;
    }

    s_events = xEventGroupCreate();
    if (s_events == NULL) {
        return ESP_ERR_NO_MEM;
    }

    return esp_event_handler_register(
        WIFI_PROV_EVENT,
        ESP_EVENT_ANY_ID,
        provisioning_event_handler,
        NULL
    );
}

bool provisioning_is_active(void)
{
    return s_active;
}

esp_err_t provisioning_ensure(void)
{
    if (s_events == NULL) {
        esp_err_t init_error = provisioning_init();
        if (init_error != ESP_OK) {
            return init_error;
        }
    }

    wifi_prov_mgr_config_t config = {
        .scheme = wifi_prov_scheme_ble,
        .scheme_event_handler = WIFI_PROV_SCHEME_BLE_EVENT_HANDLER_FREE_BTDM,
    };

    esp_err_t err = wifi_prov_mgr_init(config);
    if (err != ESP_OK) {
        return err;
    }

    bool wifi_provisioned = false;
    err = wifi_prov_mgr_is_provisioned(&wifi_provisioned);
    if (err != ESP_OK) {
        wifi_prov_mgr_deinit();
        return err;
    }

    const bool token_saved = config_store_has_token();
    char server_url[ROBO_URL_MAX];
    config_store_get_server_url(server_url, sizeof(server_url));
    const bool url_saved = valid_server_url(server_url);

    if (wifi_provisioned && token_saved && url_saved) {
        wifi_prov_mgr_deinit();
        return ESP_OK;
    }

    make_pop();
    snprintf(s_service_name, sizeof(s_service_name), "ROBO-%s", device_identity_short_id());

    wifi_prov_mgr_disable_auto_stop(1000);

    err = wifi_prov_mgr_endpoint_create(PROV_ENDPOINT);
    if (err != ESP_OK) {
        wifi_prov_mgr_deinit();
        return err;
    }

    xEventGroupClearBits(s_events, PROV_WIFI_DONE_BIT | PROV_TOKEN_DONE_BIT);
    s_active = true;
    s_token_saved = token_saved;
    app_state_set_phase(ROBO_PHASE_PROVISIONING, "Bluetooth setup");
    ui_show_provisioning(device_identity_id(), s_pop, s_service_name, "Open Robo to set up");
    ESP_LOGI(TAG, "BLE setup code %s", s_pop);

    err = wifi_prov_mgr_start_provisioning(WIFI_PROV_SECURITY_1, s_pop, s_service_name, NULL);
    if (err != ESP_OK) {
        s_active = false;
        wifi_prov_mgr_deinit();
        return err;
    }

    err = wifi_prov_mgr_endpoint_register(PROV_ENDPOINT, config_handler, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "endpoint registration failed: %s", esp_err_to_name(err));
    }

    EventBits_t bits = 0;
    if (wifi_provisioned) {
        bits |= PROV_WIFI_DONE_BIT;
    }
    if (token_saved) {
        bits |= PROV_TOKEN_DONE_BIT;
    }
    xEventGroupSetBits(s_events, bits);

    const EventBits_t required = PROV_WIFI_DONE_BIT | PROV_TOKEN_DONE_BIT;
    while ((xEventGroupGetBits(s_events) & required) != required) {
        EventBits_t observed = xEventGroupWaitBits(
            s_events,
            required,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(1000)
        );
        if ((observed & required) == required) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    wifi_prov_mgr_stop_provisioning();
    xEventGroupWaitBits(
        s_events,
        PROV_WIFI_DONE_BIT,
        pdFALSE,
        pdFALSE,
        pdMS_TO_TICKS(5000)
    );

    wifi_prov_mgr_endpoint_unregister(PROV_ENDPOINT);
    wifi_prov_mgr_deinit();

    s_active = false;
    if (!s_token_saved) {
        return ESP_ERR_INVALID_STATE;
    }

    app_state_set_phase(ROBO_PHASE_CONNECTING, "Connecting");
    return ESP_OK;
}
