#include "provisioning.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "app_config.h"
#include "app_state.h"
#include "cJSON.h"
#include "config_store.h"
#include "device_identity.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "ui.h"
#include "services/gatt/ble_svc_gatt.h"
#include "wifi_manager.h"

#define SETUP_DEVICE_NAME "Robo-Setup"
#define CONFIG_BUFFER_BYTES 1024
#define CONFIG_SAVED_BIT BIT0
#define SETUP_TASK_STACK 6144
#define SETUP_TASK_PRIORITY 5

static const char *TAG = "ble_setup";

/*
 * 128-bit UUIDs are stored least-significant byte first by NimBLE. The service
 * is 6e400001-b5a3-f393-e0a9-e50e24dcca9e; 0002/0003/0004 are the Robo
 * characteristics.
 */
static const ble_uuid128_t s_service_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e);
static const ble_uuid128_t s_device_id_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x02, 0x00, 0x40, 0x6e);
static const ble_uuid128_t s_config_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x03, 0x00, 0x40, 0x6e);
static const ble_uuid128_t s_status_uuid =
    BLE_UUID128_INIT(0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0,
                     0x93, 0xf3, 0xa3, 0xb5, 0x04, 0x00, 0x40, 0x6e);

static EventGroupHandle_t s_events;
static TaskHandle_t s_config_task;
static bool s_initialized;
static bool s_setup_mode;
static bool s_synced;
static uint8_t s_own_addr_type;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_device_id_handle;
static uint16_t s_config_handle;
static uint16_t s_status_handle;

static char s_config_buffer[CONFIG_BUFFER_BYTES];
static size_t s_config_length;
static char s_pending_config[CONFIG_BUFFER_BYTES];
static volatile bool s_pending_ready;

static void start_advertising(void);
static int gap_event(struct ble_gap_event *event, void *arg);

static void reset_config_buffer(void)
{
    memset(s_config_buffer, 0, sizeof(s_config_buffer));
    s_config_length = 0;
}

static bool setup_button_held(void)
{
#if CONFIG_ROBO_BTN_STUDY_GPIO >= 0
    gpio_config_t config = {
        .pin_bit_mask = 1ULL << CONFIG_ROBO_BTN_STUDY_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    if (gpio_config(&config) != ESP_OK) {
        return false;
    }

    return gpio_get_level((gpio_num_t)CONFIG_ROBO_BTN_STUDY_GPIO) == 0;
#else
    return false;
#endif
}

static bool valid_server_url(const char *url)
{
    if (url == NULL || url[0] == '\0') {
        return false;
    }

    if (strncmp(url, "wss://", 6) == 0) {
        return true;
    }

#if CONFIG_ROBO_ALLOW_INSECURE_WS
    return strncmp(url, "ws://", 5) == 0;
#else
    return false;
#endif
}

void provisioning_notify(const char *status)
{
    if (!s_initialized || !s_synced || s_conn_handle == BLE_HS_CONN_HANDLE_NONE ||
        s_status_handle == 0 || status == NULL || status[0] == '\0') {
        return;
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(status, strlen(status));
    if (om == NULL) {
        return;
    }

    int rc = ble_gatts_notify_custom(s_conn_handle, s_status_handle, om);
    if (rc != 0) {
        ESP_LOGW(TAG, "status notify failed: %d", rc);
    }
}

static void process_config(const char *json)
{
    cJSON *root = cJSON_Parse(json);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        provisioning_notify("error:json");
        return;
    }

    const cJSON *ssid = cJSON_GetObjectItemCaseSensitive(root, "ssid");
    const cJSON *password = cJSON_GetObjectItemCaseSensitive(root, "pass");
    const cJSON *token = cJSON_GetObjectItemCaseSensitive(root, "token");
    const cJSON *server_url = cJSON_GetObjectItemCaseSensitive(root, "serverUrl");

    bool valid = cJSON_IsString(ssid) && ssid->valuestring != NULL &&
                 strlen(ssid->valuestring) >= 1 && strlen(ssid->valuestring) <= 32 &&
                 cJSON_IsString(password) && password->valuestring != NULL &&
                 strlen(password->valuestring) <= 64 &&
                 cJSON_IsString(token) && token->valuestring != NULL &&
                 strlen(token->valuestring) >= 16 &&
                 strlen(token->valuestring) <= ROBO_TOKEN_MAX &&
                 cJSON_IsString(server_url) && server_url->valuestring != NULL &&
                 strlen(server_url->valuestring) < ROBO_URL_MAX &&
                 valid_server_url(server_url->valuestring);

    if (!valid ||
        config_store_set_wifi_credentials(ssid->valuestring, password->valuestring) != ESP_OK ||
        config_store_set_token(token->valuestring) != ESP_OK ||
        config_store_set_server_url(server_url->valuestring) != ESP_OK) {
        cJSON_Delete(root);
        provisioning_notify("error:json");
        return;
    }

    // Never log the SSID, password or device token.
    // TODO: enable NVS encryption and flash encryption before production;
    // credentials are stored in plaintext NVS today.
    ESP_LOGI(TAG, "setup payload saved");
    cJSON_Delete(root);

    provisioning_notify("saved");
    provisioning_notify("wifi_connecting");

    if (wifi_manager_is_started()) {
        // The first attempt failed; apply the new credentials without a reboot.
        wifi_manager_reconfigure();
    } else {
        xEventGroupSetBits(s_events, CONFIG_SAVED_BIT);
    }
}

static void config_task(void *arg)
{
    (void)arg;

    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        if (!s_pending_ready) {
            continue;
        }

        s_pending_ready = false;
        process_config(s_pending_config);
        memset(s_pending_config, 0, sizeof(s_pending_config));
    }
}

static int gatt_access(uint16_t conn_handle, uint16_t attr_handle,
                       struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)arg;

    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR && attr_handle == s_device_id_handle) {
        const char *device_id = device_identity_id();
        return os_mbuf_append(ctxt->om, device_id, (uint16_t)strlen(device_id)) == 0
                   ? 0
                   : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || attr_handle != s_config_handle) {
        return BLE_ATT_ERR_UNLIKELY;
    }

    uint16_t length = OS_MBUF_PKTLEN(ctxt->om);
    if (length == 0) {
        return 0;
    }

    if (s_config_length + length >= sizeof(s_config_buffer)) {
        reset_config_buffer();
        provisioning_notify("error:json");
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }

    if (os_mbuf_copydata(ctxt->om, 0, length, s_config_buffer + s_config_length) != 0) {
        reset_config_buffer();
        provisioning_notify("error:json");
        return BLE_ATT_ERR_UNLIKELY;
    }

    s_config_length += length;

    char *newline = memchr(s_config_buffer, '\n', s_config_length);
    if (newline == NULL) {
        return 0;
    }

    size_t frame_length = (size_t)(newline - s_config_buffer);
    if (frame_length == 0 || frame_length >= sizeof(s_pending_config)) {
        reset_config_buffer();
        provisioning_notify("error:json");
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }

    memcpy(s_pending_config, s_config_buffer, frame_length);
    s_pending_config[frame_length] = '\0';
    s_pending_ready = true;
    reset_config_buffer();

    if (s_config_task != NULL) {
        xTaskNotifyGive(s_config_task);
    }

    return 0;
}

static const struct ble_gatt_chr_def s_characteristics[] = {
    {
        .uuid = &s_device_id_uuid.u,
        .access_cb = gatt_access,
        .flags = BLE_GATT_CHR_F_READ,
        .val_handle = &s_device_id_handle,
    },
    {
        .uuid = &s_config_uuid.u,
        .access_cb = gatt_access,
        .flags = BLE_GATT_CHR_F_WRITE,
        .val_handle = &s_config_handle,
    },
    {
        .uuid = &s_status_uuid.u,
        .access_cb = gatt_access,
        .flags = BLE_GATT_CHR_F_NOTIFY,
        .val_handle = &s_status_handle,
    },
    {0},
};

static const struct ble_gatt_svc_def s_services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_service_uuid.u,
        .characteristics = s_characteristics,
    },
    {0},
};

static void start_advertising(void)
{
    if (!s_setup_mode || !s_synced) {
        return;
    }

    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &s_service_uuid;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;

    // 128-bit UUID + flags already fill most of the 31-byte advertising PDU,
    // so the name goes in the scan response.
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGW(TAG, "advertise fields failed: %d", rc);
        return;
    }

    struct ble_hs_adv_fields response = {0};
    response.name = (uint8_t *)SETUP_DEVICE_NAME;
    response.name_len = strlen(SETUP_DEVICE_NAME);
    response.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&response);
    if (rc != 0) {
        ESP_LOGW(TAG, "scan response fields failed: %d", rc);
    }

    struct ble_gap_adv_params params = {0};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGW(TAG, "advertise start failed: %d", rc);
    }
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                ESP_LOGI(TAG, "phone connected");
            } else {
                start_advertising();
            }
            return 0;

        case BLE_GAP_EVENT_DISCONNECT:
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            reset_config_buffer();
            ESP_LOGI(TAG, "phone disconnected");
            if (s_setup_mode) {
                start_advertising();
            }
            return 0;

        case BLE_GAP_EVENT_ADV_COMPLETE:
            if (s_setup_mode) {
                start_advertising();
            }
            return 0;

        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "mtu %d", event->mtu.value);
            return 0;

        default:
            return 0;
    }
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    s_synced = true;

    if (s_setup_mode) {
        start_advertising();
    }
}

static void on_reset(int reason)
{
    (void)reason;
    s_synced = false;
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t provisioning_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    if (s_events == NULL) {
        s_events = xEventGroupCreate();
        if (s_events == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    if (s_config_task == NULL) {
        BaseType_t created = xTaskCreate(
            config_task,
            "ble_setup",
            SETUP_TASK_STACK,
            NULL,
            SETUP_TASK_PRIORITY,
            &s_config_task
        );
        if (created != pdPASS) {
            return ESP_ERR_NO_MEM;
        }
    }

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble init failed: %s", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_att_set_preferred_mtu(247);

    int rc = ble_gatts_count_cfg(s_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "gatt count failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(s_services);
    if (rc != 0) {
        ESP_LOGE(TAG, "gatt add failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_svc_gap_device_name_set(SETUP_DEVICE_NAME);
    if (rc != 0) {
        ESP_LOGW(TAG, "device name failed: %d", rc);
    }

    s_setup_mode = true;
    s_initialized = true;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

esp_err_t provisioning_ensure(void)
{
    char token[ROBO_TOKEN_MAX + 1];
    char server_url[ROBO_URL_MAX];
    bool ready = config_store_get_token(token, sizeof(token)) &&
                 config_store_has_wifi_credentials();

    config_store_get_server_url(server_url, sizeof(server_url));
    ready = ready && valid_server_url(server_url);

    if (ready && !setup_button_held()) {
        s_setup_mode = false;
        return ESP_OK;
    }

    s_setup_mode = true;
    app_state_set_phase(ROBO_PHASE_PROVISIONING, "Bluetooth setup");
    ui_show_provisioning(
        device_identity_id(),
        "",
        SETUP_DEVICE_NAME,
        "Open the Robo app to pair"
    );

    if (s_events == NULL) {
        s_events = xEventGroupCreate();
        if (s_events == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    // Clear before the NimBLE host starts so an early config write cannot be
    // overwritten by the clear.
    xEventGroupClearBits(s_events, CONFIG_SAVED_BIT);

    esp_err_t err = provisioning_init();
    if (err != ESP_OK) {
        return err;
    }
    EventBits_t bits = xEventGroupWaitBits(
        s_events,
        CONFIG_SAVED_BIT,
        pdTRUE,
        pdTRUE,
        portMAX_DELAY
    );

    return (bits & CONFIG_SAVED_BIT) != 0 ? ESP_OK : ESP_FAIL;
}

bool provisioning_is_active(void)
{
    return s_initialized && s_setup_mode;
}

void provisioning_ws_ready(void)
{
    if (!s_setup_mode) {
        return;
    }

    provisioning_notify("ws_ok");
    provisioning_notify("saved");

    s_setup_mode = false;

    if (s_synced) {
        ble_gap_adv_stop();
    }

    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    }

    // Give the final notification a chance to leave the radio before teardown.
    vTaskDelay(pdMS_TO_TICKS(150));

    if (s_initialized) {
        nimble_port_stop();
        nimble_port_deinit();
        s_initialized = false;
        s_synced = false;
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    }

    ESP_LOGI(TAG, "BLE setup complete; radio off");
}

void provisioning_auth_failed(void)
{
    provisioning_notify("error:auth");
}
