#include <string.h>
#include <stdio.h>
#include "http_server.h"

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "settings.h"
#include "wifi_ap.h"
#include "ota.h"

static const char *TAG = "http";

#define OTA_BUF_SIZE 4096
static uint8_t s_ota_buf[OTA_BUF_SIZE];

/* ------------------------------------------------------------------------- */
/* JSON helpers                                                              */
/* ------------------------------------------------------------------------- */

static int json_get_int(cJSON *obj, const char *key, int def)
{
    cJSON *n = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsNumber(n) ? (int)cJSON_GetNumberValue(n) : def;
}

static uint8_t clamp_u8(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static void copy_str(char *dst, size_t dst_len, const char *src)
{
    if (src == NULL) {
        return;
    }
    strncpy(dst, src, dst_len - 1);
    dst[dst_len - 1] = '\0';
}

static cJSON *settings_to_json(const settings_t *s)
{
    cJSON *root = cJSON_CreateObject();
    cJSON *white = cJSON_CreateObject();
    cJSON *signal = cJSON_CreateObject();

    cJSON_AddStringToObject(root, "role", s->role);
    cJSON_AddNumberToObject(root, "brightness", s->brightness);
    cJSON_AddNumberToObject(root, "signal_speed_ms", s->signal_speed_ms);
    cJSON_AddNumberToObject(root, "signal_style", s->signal_style);
    cJSON_AddNumberToObject(root, "signal_override", s->signal_override);
    cJSON_AddNumberToObject(root, "timeout_ms", s->timeout_ms);
    cJSON_AddNumberToObject(root, "led_count", s->led_count);
    cJSON_AddStringToObject(root, "ap_password", s->ap_password);

    cJSON_AddNumberToObject(white, "r", s->white_r);
    cJSON_AddNumberToObject(white, "g", s->white_g);
    cJSON_AddNumberToObject(white, "b", s->white_b);
    cJSON_AddNumberToObject(white, "w", s->white_w);
    cJSON_AddItemToObject(root, "white", white);

    cJSON_AddNumberToObject(signal, "r", s->signal_r);
    cJSON_AddNumberToObject(signal, "g", s->signal_g);
    cJSON_AddNumberToObject(signal, "b", s->signal_b);
    cJSON_AddItemToObject(root, "signal", signal);

    return root;
}

static void settings_from_json(const char *body, settings_t *out)
{
    settings_get(out); /* start from current values -> partial update works */

    cJSON *root = cJSON_Parse(body);
    if (root == NULL) {
        return;
    }

    cJSON *role = cJSON_GetObjectItemCaseSensitive(root, "role");
    if (cJSON_IsString(role)) {
        copy_str(out->role, SETTINGS_ROLE_LEN, role->valuestring);
    }

    out->brightness       = clamp_u8(json_get_int(root, "brightness", out->brightness));
    out->signal_speed_ms  = (uint16_t)json_get_int(root, "signal_speed_ms", out->signal_speed_ms);
    out->signal_style     = clamp_u8(json_get_int(root, "signal_style", out->signal_style));
    out->signal_override  = json_get_int(root, "signal_override", out->signal_override) ? 1 : 0;
    out->timeout_ms       = (uint16_t)json_get_int(root, "timeout_ms", out->timeout_ms);
    out->led_count        = clamp_u8(json_get_int(root, "led_count", out->led_count));
    if (out->led_count == 0) {
        out->led_count = 1;
    }

    cJSON *ap_pass = cJSON_GetObjectItemCaseSensitive(root, "ap_password");
    if (cJSON_IsString(ap_pass)) {
        copy_str(out->ap_password, SETTINGS_AP_PASS_LEN, ap_pass->valuestring);
    }

    cJSON *white = cJSON_GetObjectItemCaseSensitive(root, "white");
    if (cJSON_IsObject(white)) {
        out->white_r = clamp_u8(json_get_int(white, "r", out->white_r));
        out->white_g = clamp_u8(json_get_int(white, "g", out->white_g));
        out->white_b = clamp_u8(json_get_int(white, "b", out->white_b));
        out->white_w = clamp_u8(json_get_int(white, "w", out->white_w));
    }

    cJSON *signal = cJSON_GetObjectItemCaseSensitive(root, "signal");
    if (cJSON_IsObject(signal)) {
        out->signal_r = clamp_u8(json_get_int(signal, "r", out->signal_r));
        out->signal_g = clamp_u8(json_get_int(signal, "g", out->signal_g));
        out->signal_b = clamp_u8(json_get_int(signal, "b", out->signal_b));
    }

    cJSON_Delete(root);
}

static esp_err_t send_json(httpd_req_t *req, cJSON *obj, const char *status)
{
    char *body = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (body == NULL) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "json error");
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_status(req, status);
    esp_err_t err = httpd_resp_sendstr(req, body);
    cJSON_free(body);
    return err;
}

/* ------------------------------------------------------------------------- */
/* Handlers                                                                  */
/* ------------------------------------------------------------------------- */

static esp_err_t get_info_handler(httpd_req_t *req)
{
    settings_t s;
    settings_get(&s);

    cJSON *root = cJSON_CreateObject();

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char mac_str[18];
    snprintf(mac_str, sizeof(mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    const esp_app_desc_t *desc = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *boot = esp_ota_get_boot_partition();

    cJSON_AddStringToObject(root, "app", "audi-led-lamps");
    cJSON_AddStringToObject(root, "device_id", mac_str);
    cJSON_AddStringToObject(root, "ssid", wifi_ap_get_ssid());
    cJSON_AddStringToObject(root, "fw_version", desc->version);
    cJSON_AddStringToObject(root, "fw_date", desc->date);
    cJSON_AddStringToObject(root, "fw_time", desc->time);
    cJSON_AddStringToObject(root, "idf_version", desc->idf_ver);
    cJSON_AddStringToObject(root, "running_partition",
                            running ? running->label : "?");
    cJSON_AddStringToObject(root, "boot_partition",
                            boot ? boot->label : "?");
    cJSON_AddBoolToObject(root, "rollback_available",
                          esp_ota_check_rollback_is_possible());
    cJSON_AddItemToObject(root, "settings", settings_to_json(&s));

    return send_json(req, root, "200");
}

static esp_err_t get_settings_handler(httpd_req_t *req)
{
    settings_t s;
    settings_get(&s);
    return send_json(req, settings_to_json(&s), "200");
}

static esp_err_t put_settings_handler(httpd_req_t *req)
{
    char buf[512];
    int total = req->content_len;
    if (total <= 0 || total > (int)sizeof(buf)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "invalid body size");
        return ESP_FAIL;
    }

    int received = 0;
    while (received < total) {
        int ret = httpd_req_recv(req, buf + received, total - received);
        if (ret <= 0) {
            if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "receive failed");
            return ESP_FAIL;
        }
        received += ret;
    }
    buf[received] = '\0';

    settings_t updated;
    settings_from_json(buf, &updated);

    esp_err_t err = settings_set(&updated);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "nvs write failed");
        return ESP_FAIL;
    }

    return send_json(req, settings_to_json(&updated), "200");
}

static void ota_restart_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1500));
    ESP_LOGI(TAG, "Restart do nowego firmware...");
    esp_restart();
}

static esp_err_t post_ota_handler(httpd_req_t *req)
{
    if (req->content_len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "empty firmware");
        return ESP_FAIL;
    }

    esp_err_t err = ota_start((size_t)req->content_len);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota begin failed");
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    while (remaining > 0) {
        int chunk = remaining < OTA_BUF_SIZE ? remaining : OTA_BUF_SIZE;
        int received = httpd_req_recv(req, (char *)s_ota_buf, chunk);
        if (received <= 0) {
            if (received == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            ota_abort();
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "receive failed");
            return ESP_FAIL;
        }

        esp_err_t werr = ota_write_chunk(s_ota_buf, (size_t)received);
        if (werr != ESP_OK) {
            ota_abort();
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota write failed");
            return ESP_FAIL;
        }
        remaining -= received;
    }

    err = ota_complete();
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota validate failed");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_sendstr(req, "OK");
    xTaskCreate(ota_restart_task, "ota_restart", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t root_handler(httpd_req_t *req)
{
    const char *resp = "{\"app\":\"audi-led-lamps\",\"status\":\"ok\"}";
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, resp);
}

/* ------------------------------------------------------------------------- */
/* Server setup                                                              */
/* ------------------------------------------------------------------------- */

esp_err_t http_server_start(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_uri_handlers = 8;

    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        return err;
    }

    const httpd_uri_t root = {
        .uri = "/", .method = HTTP_GET, .handler = root_handler, .user_ctx = NULL
    };
    const httpd_uri_t info = {
        .uri = "/api/info", .method = HTTP_GET, .handler = get_info_handler, .user_ctx = NULL
    };
    const httpd_uri_t get_settings = {
        .uri = "/api/settings", .method = HTTP_GET, .handler = get_settings_handler, .user_ctx = NULL
    };
    const httpd_uri_t put_settings = {
        .uri = "/api/settings", .method = HTTP_PUT, .handler = put_settings_handler, .user_ctx = NULL
    };
    const httpd_uri_t ota = {
        .uri = "/api/ota", .method = HTTP_POST, .handler = post_ota_handler, .user_ctx = NULL
    };

    httpd_register_uri_handler(server, &root);
    httpd_register_uri_handler(server, &info);
    httpd_register_uri_handler(server, &get_settings);
    httpd_register_uri_handler(server, &put_settings);
    httpd_register_uri_handler(server, &ota);

    ESP_LOGI(TAG, "HTTP serwer uruchomiony na porcie 80");
    return ESP_OK;
}
