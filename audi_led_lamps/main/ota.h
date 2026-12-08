#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Begin writing a new image to the next OTA partition. */
esp_err_t ota_start(size_t image_size);

/* Append a chunk. */
esp_err_t ota_write_chunk(const uint8_t *data, size_t len);

/* Finish and validate the image, then select it as the boot partition.
 * Does NOT restart the chip - the caller decides when to reboot. */
esp_err_t ota_complete(void);

/* Discard an in-progress OTA. */
void ota_abort(void);

#ifdef __cplusplus
}
#endif
