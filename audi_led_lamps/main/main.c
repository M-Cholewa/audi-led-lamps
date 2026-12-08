#include <stdio.h>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "http_server.h"
#include "led_strip.h"
#include "settings.h"
#include "wifi_ap.h"

static const char *TAG = "main";

void app_main(void)
{
    ESP_ERROR_CHECK(settings_init());

    /* Mark the running image as valid so OTA + rollback protection behave
     * correctly (required before starting a new OTA when rollback is on). */
    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err != ESP_OK && err != ESP_ERR_OTA_VALIDATE_FAILED) {
        ESP_LOGW(TAG, "mark_app_valid: %s", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(led_strip_init());

    settings_t s;
    settings_get(&s);

    ESP_ERROR_CHECK(wifi_ap_init(s.ap_password));
    ESP_ERROR_CHECK(http_server_start());

    xTaskCreate(led_strip_task, "led_strip", 4096, NULL, 5, NULL);

    ESP_LOGI(TAG, "Audi LED Lamps gotowe (fw %s, %s %s)",
             esp_app_get_description()->version,
             esp_app_get_description()->date,
             esp_app_get_description()->time);
}
