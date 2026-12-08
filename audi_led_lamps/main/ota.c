#include "ota.h"

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"

static const char *TAG = "ota";

static esp_ota_handle_t s_handle = 0;
static const esp_partition_t *s_partition = NULL;
static bool s_active = false;

esp_err_t ota_start(size_t image_size)
{
    if (s_active) {
        return ESP_ERR_INVALID_STATE;
    }

    s_partition = esp_ota_get_next_update_partition(NULL);
    if (s_partition == NULL) {
        ESP_LOGE(TAG, "Nie znaleziono wolnej partycji OTA");
        return ESP_ERR_NOT_FOUND;
    }

    const size_t size = (image_size == 0) ? OTA_SIZE_UNKNOWN : image_size;
    esp_err_t err = esp_ota_begin(s_partition, size, &s_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin nie powiodlo sie: %s", esp_err_to_name(err));
        return err;
    }

    s_active = true;
    ESP_LOGI(TAG, "OTA rozpoczete -> %s", s_partition->label);
    return ESP_OK;
}

esp_err_t ota_write_chunk(const uint8_t *data, size_t len)
{
    if (!s_active) {
        return ESP_ERR_INVALID_STATE;
    }
    return esp_ota_write(s_handle, data, len);
}

esp_err_t ota_complete(void)
{
    if (!s_active) {
        return ESP_ERR_INVALID_STATE;
    }
    s_active = false;

    esp_err_t err = esp_ota_end(s_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end nie powiodlo sie: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_ota_set_boot_partition(s_partition);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition nie powiodlo sie: %s",
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "OTA zakonczone - nowa partycja startowa: %s", s_partition->label);
    return ESP_OK;
}

void ota_abort(void)
{
    if (s_active) {
        esp_ota_abort(s_handle);
        s_active = false;
        ESP_LOGW(TAG, "OTA przerwane");
    }
}
