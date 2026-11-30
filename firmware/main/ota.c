#include "ota.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "app_config.h"
#include "app_state.h"
#include "cJSON.h"
#include "config_store.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "reminders.h"
#include "ui.h"

#define OTA_PENDING_SECURITY_KEY "ota_pending"
#define OTA_MANIFEST_MAX_BYTES 8192

static const char *TAG = "ota";
static volatile bool s_running;
static bool s_poll_started;
static esp_timer_handle_t s_health_timer;

typedef struct {
    robo_ota_info_t info;
} ota_job_t;

static bool is_https_url(const char *url)
{
    return url != NULL && strncmp(url, "https://", 8) == 0;
}

static int version_segment(const char **cursor)
{
    char *end = NULL;
    long value = strtol(*cursor, &end, 10);
    if (end == *cursor) {
        return 0;
    }
    *cursor = end;
    return value > 0 ? (int)value : 0;
}

static int version_compare(const char *left, const char *right)
{
    while (*left != '\0' && !isdigit((unsigned char)*left)) {
        left++;
    }
    while (*right != '\0' && !isdigit((unsigned char)*right)) {
        right++;
    }

    for (int part = 0; part < 4; part++) {
        int a = version_segment(&left);
        int b = version_segment(&right);
        if (a != b) {
            return a < b ? -1 : 1;
        }
        if (*left == '.') {
            left++;
        }
        if (*right == '.') {
            right++;
        }
    }

    return 0;
}

static bool sha256_partition(
    const esp_partition_t *partition,
    size_t image_size,
    char out_hex[65]
)
{
    mbedtls_sha256_context context;
    mbedtls_sha256_init(&context);
    if (mbedtls_sha256_starts(&context, 0) != 0) {
        mbedtls_sha256_free(&context);
        return false;
    }

    uint8_t buffer[4096];
    size_t offset = 0;
    while (offset < image_size) {
        size_t chunk = image_size - offset;
        if (chunk > sizeof(buffer)) {
            chunk = sizeof(buffer);
        }
        if (esp_partition_read(partition, offset, buffer, chunk) != ESP_OK) {
            mbedtls_sha256_free(&context);
            return false;
        }
        if (mbedtls_sha256_update(&context, buffer, chunk) != 0) {
            mbedtls_sha256_free(&context);
            return false;
        }
        offset += chunk;
    }

    uint8_t digest[32];
    if (mbedtls_sha256_finish(&context, digest) != 0) {
        mbedtls_sha256_free(&context);
        return false;
    }
    mbedtls_sha256_free(&context);

    for (size_t index = 0; index < sizeof(digest); index++) {
        snprintf(&out_hex[index * 2], 3, "%02x", digest[index]);
    }
    out_hex[64] = '\0';
    return true;
}

static bool manifest_string(cJSON *root, const char *name, char *out, size_t out_len)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        return false;
    }

    strlcpy(out, item->valuestring, out_len);
    return true;
}

static bool manifest_number(cJSON *root, const char *name, long *out)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);
    if (!cJSON_IsNumber(item)) {
        return false;
    }

    *out = (long)item->valuedouble;
    return true;
}

static esp_err_t fetch_manifest(const char *url, robo_ota_info_t *info)
{
    if (!is_https_url(url)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_http_client_config_t config = {
        .url = url,
        .timeout_ms = 15000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .keep_alive_enable = true,
        .max_redirection_count = 3,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_http_client_set_header(client, "Accept", "application/json");
    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        return err;
    }

    char final_url[ROBO_URL_MAX] = {0};
    if (esp_http_client_get_url(client, final_url, sizeof(final_url)) != ESP_OK ||
        !is_https_url(final_url)) {
        ESP_LOGE(TAG, "OTA manifest redirected away from HTTPS");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_INVALID_RESPONSE;
    }

    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status != 200) {
        ESP_LOGW(TAG, "manifest returned HTTP %d", status);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    char *body = malloc(OTA_MANIFEST_MAX_BYTES + 1);
    if (body == NULL) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_ERR_NO_MEM;
    }

    size_t used = 0;
    while (used < OTA_MANIFEST_MAX_BYTES) {
        int read = esp_http_client_read(client, body + used, OTA_MANIFEST_MAX_BYTES - used);
        if (read <= 0) {
            break;
        }
        used += (size_t)read;
    }
    body[used] = '\0';

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (root == NULL) {
        return ESP_ERR_INVALID_RESPONSE;
    }

    bool valid = true;
    char version[40] = {0};
    char image_url[ROBO_URL_MAX] = {0};
    char sha256[65] = {0};
    long number = 0;

    if (manifest_string(root, "version", version, sizeof(version))) {
        strlcpy(info->version, version, sizeof(info->version));
    }
    if (manifest_string(root, "url", image_url, sizeof(image_url))) {
        strlcpy(info->url, image_url, sizeof(info->url));
    }
    if (manifest_string(root, "sha256", sha256, sizeof(sha256))) {
        strlcpy(info->sha256, sha256, sizeof(info->sha256));
    }
    if (manifest_string(root, "signature", info->signature, sizeof(info->signature))) {
        ESP_LOGI(TAG, "manifest signature present");
    }
    if (manifest_number(root, "securityVersion", &number) ||
        manifest_number(root, "security_version", &number)) {
        info->security_version = (int)number;
    }
    if (manifest_number(root, "size", &number)) {
        info->size = number;
    }

    if (!is_https_url(info->url)) {
        valid = false;
    }

    cJSON_Delete(root);
    return valid ? ESP_OK : ESP_ERR_INVALID_RESPONSE;
}

static void ota_health_timeout(void *arg)
{
    (void)arg;
    ESP_LOGE(TAG, "new firmware did not become healthy, rolling back");
    esp_ota_mark_app_invalid_rollback_and_reboot();
}

static esp_err_t verify_partition_hash(
    const esp_partition_t *partition,
    size_t image_size,
    const char *expected_hex
)
{
    char actual[65];
    if (!sha256_partition(partition, image_size, actual)) {
        return ESP_FAIL;
    }

    if (strcasecmp(actual, expected_hex) != 0) {
        ESP_LOGE(TAG, "OTA hash mismatch");
        ESP_LOGE(TAG, "expected %s", expected_hex);
        ESP_LOGE(TAG, "actual   %s", actual);
        return ESP_ERR_INVALID_CRC;
    }

    return ESP_OK;
}

static void ota_job_task(void *arg)
{
    ota_job_t *job = arg;
    robo_ota_info_t *info = &job->info;

    app_state_set_phase(ROBO_PHASE_BOOT, "Updating firmware");
    ui_show_error("Updating Robo", "Keep the device powered on");

    if (info->manifest_url[0] != '\0') {
        robo_ota_info_t manifest = {0};
        if (fetch_manifest(info->manifest_url, &manifest) == ESP_OK) {
            info->security_version = manifest.security_version;
            strlcpy(info->url, manifest.url, sizeof(info->url));
            strlcpy(info->sha256, manifest.sha256, sizeof(info->sha256));
            strlcpy(info->signature, manifest.signature, sizeof(info->signature));
            if (manifest.version[0] != '\0') {
                strlcpy(info->version, manifest.version, sizeof(info->version));
            }
            if (manifest.size > 0) {
                info->size = manifest.size;
            }
        } else {
            ESP_LOGE(TAG, "failed to load OTA manifest");
            goto fail;
        }
    } else {
        char configured_url[ROBO_URL_MAX];
        config_store_get_ota_manifest_url(configured_url, sizeof(configured_url));
        if (configured_url[0] != '\0') {
            robo_ota_info_t manifest = {0};
            if (fetch_manifest(configured_url, &manifest) == ESP_OK) {
                if (info->url[0] == '\0') {
                    strlcpy(info->url, manifest.url, sizeof(info->url));
                }
                if (info->sha256[0] == '\0') {
                    strlcpy(info->sha256, manifest.sha256, sizeof(info->sha256));
                }
                if (info->version[0] == '\0') {
                    strlcpy(info->version, manifest.version, sizeof(info->version));
                }
                if (info->security_version == 0) {
                    info->security_version = manifest.security_version;
                }
                if (info->size == 0) {
                    info->size = manifest.size;
                }
                if (info->signature[0] == '\0') {
                    strlcpy(info->signature, manifest.signature, sizeof(info->signature));
                }
            }
        }
    }

    if (!is_https_url(info->url)) {
        ESP_LOGE(TAG, "OTA URL must use HTTPS");
        goto fail;
    }
    if (strlen(info->sha256) != 64) {
        ESP_LOGE(TAG, "OTA manifest is missing a SHA-256 digest");
        goto fail;
    }
    if (info->security_version > 0 &&
        (uint32_t)info->security_version < config_store_get_ota_security_version()) {
        ESP_LOGE(TAG, "OTA security version would roll back");
        goto fail;
    }

    const esp_app_desc_t *running = esp_app_get_description();
    if (info->version[0] != '\0' && version_compare(info->version, running->version) <= 0) {
        ESP_LOGI(TAG, "firmware %s is not newer than %s", info->version, running->version);
        app_state_set_phase(ROBO_PHASE_IDLE, "up to date");
        ui_show_home();
        goto done;
    }

    esp_http_client_config_t http_config = {
        .url = info->url,
        .timeout_ms = 30000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .keep_alive_enable = true,
    };
    esp_https_ota_config_t ota_config = {
        .http_config = &http_config,
        .bulk_flash_erase = false,
    };

    esp_https_ota_handle_t handle = NULL;
    esp_err_t err = esp_https_ota_begin(&ota_config, &handle);
    if (err != ESP_OK || handle == NULL) {
        ESP_LOGE(TAG, "OTA begin failed: %s", esp_err_to_name(err));
        goto fail;
    }

    esp_app_desc_t incoming;
    if (esp_https_ota_get_img_desc(handle, &incoming) != ESP_OK) {
        ESP_LOGE(TAG, "cannot read incoming image description");
        esp_https_ota_abort(handle);
        goto fail;
    }

    if (version_compare(incoming.version, running->version) <= 0) {
        ESP_LOGE(TAG, "incoming image %s is not newer than %s", incoming.version, running->version);
        esp_https_ota_abort(handle);
        goto fail;
    }

    while (true) {
        err = esp_https_ota_perform(handle);
        if (err != ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            break;
        }
    }

    if (!esp_https_ota_is_complete_data_received(handle)) {
        ESP_LOGE(TAG, "OTA download incomplete");
        esp_https_ota_abort(handle);
        goto fail;
    }

    int image_size = esp_https_ota_get_image_len_read(handle);
    if (image_size <= 0 || (info->size > 0 && image_size != info->size)) {
        ESP_LOGE(TAG, "OTA size mismatch: got %d expected %ld", image_size, info->size);
        esp_https_ota_abort(handle);
        goto fail;
    }

    const esp_partition_t *update = esp_ota_get_next_update_partition(NULL);
    if (update == NULL) {
        ESP_LOGE(TAG, "no OTA partition available");
        esp_https_ota_abort(handle);
        goto fail;
    }

    char expected[65];
    strlcpy(expected, info->sha256, sizeof(expected));
    if (verify_partition_hash(update, (size_t)image_size, expected) != ESP_OK) {
        esp_https_ota_abort(handle);
        goto fail;
    }

    err = esp_https_ota_finish(handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OTA image validation failed: %s", esp_err_to_name(err));
        goto fail;
    }

    if ((uint32_t)info->security_version > config_store_get_ota_security_version()) {
        config_store_set_u32(OTA_PENDING_SECURITY_KEY, (uint32_t)info->security_version);
    } else {
        config_store_erase_key(OTA_PENDING_SECURITY_KEY);
    }

    ESP_LOGI(TAG, "OTA %s installed, restarting", incoming.version);
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();

fail:
    s_running = false;
    app_state_set_phase(ROBO_PHASE_ERROR, "Update failed");
    ui_show_error("Update failed", "Robo will keep running the current version");
    vTaskDelay(pdMS_TO_TICKS(3000));
    app_state_set_phase(ROBO_PHASE_IDLE, "update failed");
    if (!reminders_alarm_active()) {
        ui_show_home();
    }

done:
    s_running = false;
    free(job);
    vTaskDelete(NULL);
}

static void start_job(const robo_ota_info_t *info)
{
    if (s_running) {
        return;
    }
    s_running = true;

    ota_job_t *job = calloc(1, sizeof(*job));
    if (job == NULL) {
        s_running = false;
        return;
    }

    if (info != NULL) {
        job->info = *info;
    } else {
        config_store_get_ota_manifest_url(job->info.manifest_url, sizeof(job->info.manifest_url));
    }

    BaseType_t created = xTaskCreatePinnedToCore(
        ota_job_task,
        "ota",
        16384,
        job,
        3,
        NULL,
        0
    );
    if (created != pdPASS) {
        free(job);
        s_running = false;
    }
}

static void ota_poll_task(void *arg)
{
    (void)arg;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(60000));
        if (s_running) {
            continue;
        }

        char url[ROBO_URL_MAX];
        config_store_get_ota_manifest_url(url, sizeof(url));
        if (url[0] == '\0') {
            vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_ROBO_OTA_POLL_HOURS * 3600 * 1000));
            continue;
        }

        robo_ota_info_t info = {0};
        strlcpy(info.manifest_url, url, sizeof(info.manifest_url));
        start_job(&info);

        vTaskDelay(pdMS_TO_TICKS((uint32_t)CONFIG_ROBO_OTA_POLL_HOURS * 3600 * 1000));
    }
}

esp_err_t ota_init(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (running != NULL &&
        esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_timer_create_args_t args = {
            .callback = ota_health_timeout,
            .name = "ota_health",
        };
        if (esp_timer_create(&args, &s_health_timer) == ESP_OK) {
            esp_timer_start_once(s_health_timer, (uint64_t)ROBO_BOOT_HEALTH_TIMEOUT_MS * 1000);
        }
    }

    return ESP_OK;
}

void ota_confirm_boot(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (running == NULL ||
        esp_ota_get_state_partition(running, &state) != ESP_OK ||
        state != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }

    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "failed to confirm firmware: %s", esp_err_to_name(err));
        return;
    }

    if (s_health_timer != NULL) {
        esp_timer_stop(s_health_timer);
        esp_timer_delete(s_health_timer);
        s_health_timer = NULL;
    }

    uint32_t pending = 0;
    if (config_store_get_u32(OTA_PENDING_SECURITY_KEY, &pending) == ESP_OK) {
        config_store_set_ota_security_version(pending);
        config_store_erase_key(OTA_PENDING_SECURITY_KEY);
    }

    ESP_LOGI(TAG, "firmware confirmed healthy");
}

void ota_handle_available(const robo_ota_info_t *info)
{
    if (info == NULL || s_running) {
        return;
    }
    start_job(info);
}

void ota_request_check(void)
{
    if (s_poll_started) {
        return;
    }
    s_poll_started = true;

    BaseType_t created = xTaskCreatePinnedToCore(
        ota_poll_task,
        "ota_poll",
        4096,
        NULL,
        2,
        NULL,
        0
    );
    if (created != pdPASS) {
        s_poll_started = false;
    }
}

bool ota_is_running(void)
{
    return s_running;
}
