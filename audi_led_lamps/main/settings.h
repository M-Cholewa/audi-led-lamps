#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SETTINGS_ROLE_LEN      16
#define SETTINGS_AP_PASS_LEN   32
#define SETTINGS_DEFAULT_AP_PASSWORD "audi-led123"

/* Animation styles for the turn-signal effect. */
typedef enum {
    SIGNAL_STYLE_FILL  = 0, /* progressive fill from the start of the strip */
    SIGNAL_STYLE_CHASE = 1, /* a few lit pixels chase along the strip    */
    SIGNAL_STYLE_BLINK = 2, /* the whole strip blinks on/off             */
} signal_style_t;

/*
 * All user-tunable parameters. This struct is mirrored 1:1 by the Android
 * app (as JSON) and persisted as a single NVS blob.
 */
typedef struct {
    char role[SETTINGS_ROLE_LEN];   /* "LEWE" / "PRAWE" / "" */
    uint8_t brightness;             /* master brightness 0..255 */
    uint8_t white_r, white_g, white_b, white_w;  /* resting (DRL) white */
    uint8_t signal_r, signal_g, signal_b;        /* turn-signal colour  */
    uint16_t signal_speed_ms;       /* animation step period */
    uint8_t signal_style;           /* signal_style_t */
    uint8_t signal_override;        /* 1 = force turn-signal animation (test toggle) */
    uint16_t timeout_ms;            /* delay before returning to white */
    uint8_t led_count;              /* number of pixels on the strip  */
    char ap_password[SETTINGS_AP_PASS_LEN]; /* SoftAP password */
} settings_t;

/* Initialise NVS, load stored settings (or defaults on first boot). */
esp_err_t settings_init(void);

/* Copy the current settings (thread-safe). */
void settings_get(settings_t *out);

/* Monotonic counter bumped on every settings_set(); used to detect changes. */
uint32_t settings_get_version(void);

/* Persist and apply new settings (thread-safe). */
esp_err_t settings_set(const settings_t *in);

/* Restore factory defaults (keeps the rest of NVS intact). */
esp_err_t settings_reset(void);

#ifdef __cplusplus
}
#endif
