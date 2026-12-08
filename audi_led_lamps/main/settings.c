#include <string.h>
#include "settings.h"

#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "settings";

#define NVS_NAMESPACE      "settings"
#define NVS_BLOB_KEY       "cfg"
#define SETTINGS_VERSION   1U

/* Wrapper so we can bump the format in the future without losing data. */
typedef struct {
    uint32_t version;
    settings_t cfg;
} settings_persist_t;

static settings_t s_settings;
static SemaphoreHandle_t s_lock = NULL;
static uint32_t s_version = 0;

static void settings_defaults(settings_t *s)
{
    memset(s, 0, sizeof(*s));
    s->brightness       = 255;
    s->white_w          = 255;
    s->white_r          = 0;
    s->white_g          = 0;
    s->white_b          = 0;
    s->signal_r         = 255;
    s->signal_g         = 32;
    s->signal_b         = 0;
    s->signal_speed_ms  = 15;
    s->signal_style     = SIGNAL_STYLE_FILL;
    s->timeout_ms       = 1500;
    s->led_count        = 30;
    strncpy(s->ap_password, SETTINGS_DEFAULT_AP_PASSWORD, SETTINGS_AP_PASS_LEN - 1);
    s->ap_password[SETTINGS_AP_PASS_LEN - 1] = '\0';
}

esp_err_t settings_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    settings_defaults(&s_settings);

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        return err;
    }

    nvs_handle_t handle;
    err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }

    settings_persist_t stored;
    size_t required = sizeof(stored);
    err = nvs_get_blob(handle, NVS_BLOB_KEY, &stored, &required);
    if (err == ESP_OK && required == sizeof(stored) && stored.version == SETTINGS_VERSION) {
        s_settings = stored.cfg;
        ESP_LOGI(TAG, "Wczytano ustawienia z NVS (rola: '%s')", s_settings.role);
    } else {
        /* First boot or incompatible format -> write defaults. */
        settings_persist_t fresh = {
            .version = SETTINGS_VERSION,
            .cfg = s_settings,
        };
        nvs_set_blob(handle, NVS_BLOB_KEY, &fresh, sizeof(fresh));
        nvs_commit(handle);
        ESP_LOGI(TAG, "Brak/niezgodne ustawienia - zapisano domyslne");
    }

    nvs_close(handle);
    return ESP_OK;
}

void settings_get(settings_t *out)
{
    if (out == NULL) {
        return;
    }
    if (s_lock != NULL && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        *out = s_settings;
        xSemaphoreGive(s_lock);
    } else {
        *out = s_settings;
    }
}

esp_err_t settings_set(const settings_t *in)
{
    if (in == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    s_settings = *in;
    s_version++;
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    settings_persist_t to_store = {
        .version = SETTINGS_VERSION,
        .cfg = *in,
    };
    err = nvs_set_blob(handle, NVS_BLOB_KEY, &to_store, sizeof(to_store));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Zapisano nowe ustawienia");
    }
    return err;
}

esp_err_t settings_reset(void)
{
    settings_t fresh;
    settings_defaults(&fresh);
    return settings_set(&fresh);
}

uint32_t settings_get_version(void)
{
    uint32_t version;
    if (s_lock != NULL && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        version = s_version;
        xSemaphoreGive(s_lock);
    } else {
        version = s_version;
    }
    return version;
}
