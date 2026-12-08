#include <string.h>
#include <stdio.h>
#include "wifi_ap.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"

static const char *TAG = "wifi_ap";

#define AP_MAX_CONN 4

static char s_ssid[32] = {0};

const char *wifi_ap_get_ssid(void)
{
    return s_ssid;
}

esp_err_t wifi_ap_init(const char *password)
{
    if (password == NULL || password[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_netif_create_default_wifi_ap();

    const wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t mac[6] = {0};
    err = esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    if (err != ESP_OK) {
        return err;
    }
    snprintf(s_ssid, sizeof(s_ssid), "AUDI-LED-%02X%02X%02X",
             mac[3], mac[4], mac[5]);

    wifi_config_t wifi_config = {0};
    wifi_config.ap.ssid_len = 0;
    wifi_config.ap.channel = 1;
    wifi_config.ap.max_connection = AP_MAX_CONN;
    wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
    strncpy((char *)wifi_config.ap.ssid, s_ssid, sizeof(wifi_config.ap.ssid));
    strncpy((char *)wifi_config.ap.password, password,
            sizeof(wifi_config.ap.password) - 1);

    err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_wifi_start();
    if (err != ESP_OK) {
        return err;
    }

    ESP_LOGI(TAG, "SoftAP gotowy: SSID=%s (IP 192.168.4.1)", s_ssid);
    return ESP_OK;
}
