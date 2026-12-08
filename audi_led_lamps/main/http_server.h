#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Start the HTTP server on port 80. Must be called after WiFi AP is up. */
esp_err_t http_server_start(void);

#ifdef __cplusplus
}
#endif
