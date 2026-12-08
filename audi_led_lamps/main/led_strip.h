#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Configure the RMT channel, strip GPIO and turn-signal input GPIO. */
esp_err_t led_strip_init(void);

/* FreeRTOS task body: renders the strip forever, driven by settings. */
void led_strip_task(void *arg);

#ifdef __cplusplus
}
#endif
