#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bring up the SoftAP. SSID is derived from the MAC (AUDI-LED-XXXXXX). */
esp_err_t wifi_ap_init(const char *password);

/* Returns the configured SSID (valid after wifi_ap_init). */
const char *wifi_ap_get_ssid(void);

#ifdef __cplusplus
}
#endif
