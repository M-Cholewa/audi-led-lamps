#include <string.h>
#include "led_strip.h"
#include "settings.h"

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "led";

#define LED_STRIP_GPIO    GPIO_NUM_17   /* XIAO D7 */
#define TURN_SIGNAL_GPIO  GPIO_NUM_20   /* XIAO D9 */
#define LED_COUNT_MAX     64
#define RMT_RESOLUTION_HZ 10000000
#define INPUT_POLL_MS     5
#define CHASE_WINDOW      3

static uint8_t s_led_data[LED_COUNT_MAX * 4];
static rmt_channel_handle_t s_tx_channel = NULL;
static rmt_encoder_handle_t s_encoder = NULL;
static rmt_transmit_config_t s_transmit_config;

/* WS2814 timing (10 MHz resolution -> 1 tick = 100 ns). */
static const rmt_symbol_word_t ws2814_bit0 = {
    .duration0 = 3, .level0 = 1,
    .duration1 = 9, .level1 = 0,
};
static const rmt_symbol_word_t ws2814_bit1 = {
    .duration0 = 6, .level0 = 1,
    .duration1 = 6, .level1 = 0,
};

static inline uint8_t scale8(uint8_t value, uint8_t brightness)
{
    return (uint8_t)(((uint16_t)value * brightness) / 255);
}

/* FreeRTOS here runs at 100 Hz (1 tick = 10 ms), so small millisecond values
 * can round down to 0 ticks and make vTaskDelay(0) a busy loop that starves
 * the idle task. Always return at least one tick. */
static inline TickType_t ms_ticks(uint32_t ms)
{
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    return ticks > 0 ? ticks : 1;
}

static void set_pixel_rgbw(size_t pixel, uint8_t r, uint8_t g, uint8_t b, uint8_t w)
{
    const size_t offset = pixel * 4;
    /* Strip channel order: W,R,B,G. */
    s_led_data[offset]     = w;
    s_led_data[offset + 1] = r;
    s_led_data[offset + 2] = b;
    s_led_data[offset + 3] = g;
}

static void fill_strip(uint8_t r, uint8_t g, uint8_t b, uint8_t w, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        set_pixel_rgbw(i, r, g, b, w);
    }
}

static void clear_strip(size_t count)
{
    memset(s_led_data, 0, count * 4);
}

static void transmit_strip(size_t pixel_count)
{
    ESP_ERROR_CHECK(rmt_transmit(s_tx_channel, s_encoder, s_led_data,
                                 pixel_count * 4, &s_transmit_config));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(s_tx_channel, -1));
}

esp_err_t led_strip_init(void)
{
    const gpio_config_t signal_input_config = {
        .pin_bit_mask = 1ULL << TURN_SIGNAL_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&signal_input_config);
    if (err != ESP_OK) {
        return err;
    }

    const rmt_tx_channel_config_t tx_channel_config = {
        .gpio_num          = LED_STRIP_GPIO,
        .clk_src           = RMT_CLK_SRC_DEFAULT,
        .resolution_hz     = RMT_RESOLUTION_HZ,
        .mem_block_symbols = 64,
        .trans_queue_depth = 1,
    };
    err = rmt_new_tx_channel(&tx_channel_config, &s_tx_channel);
    if (err != ESP_OK) {
        return err;
    }

    const rmt_bytes_encoder_config_t encoder_config = {
        .bit0 = ws2814_bit0,
        .bit1 = ws2814_bit1,
        .flags.msb_first = 1,
    };
    err = rmt_new_bytes_encoder(&encoder_config, &s_encoder);
    if (err != ESP_OK) {
        return err;
    }
    err = rmt_enable(s_tx_channel);
    if (err != ESP_OK) {
        return err;
    }

    s_transmit_config.loop_count = 0;
    s_transmit_config.flags.eot_level = 0;

    return ESP_OK;
}

static void render_white(const settings_t *s)
{
    const uint8_t r = scale8(s->white_r, s->brightness);
    const uint8_t g = scale8(s->white_g, s->brightness);
    const uint8_t b = scale8(s->white_b, s->brightness);
    const uint8_t w = scale8(s->white_w, s->brightness);
    fill_strip(r, g, b, w, s->led_count);
}

static void render_signal(const settings_t *s, size_t position)
{
    const uint8_t r = scale8(s->signal_r, s->brightness);
    const uint8_t g = scale8(s->signal_g, s->brightness);
    const uint8_t b = scale8(s->signal_b, s->brightness);
    const size_t count = s->led_count;

    clear_strip(count);

    switch (s->signal_style) {
    case SIGNAL_STYLE_CHASE: {
        /* position cycles 1..count; convert to a 0-based head index. */
        for (size_t i = 0; i < CHASE_WINDOW; i++) {
            const size_t idx = (position - 1 + i) % count;
            set_pixel_rgbw(idx, r, g, b, 0);
        }
        break;
    }
    case SIGNAL_STYLE_BLINK: {
        /* position is used as an on/off toggle bit. */
        if (position & 1) {
            fill_strip(r, g, b, 0, count);
        }
        break;
    }
    case SIGNAL_STYLE_FILL:
    default: {
        for (size_t i = 0; i < count; i++) {
            if (i < position) {
                set_pixel_rgbw(i, r, g, b, 0);
            }
        }
        break;
    }
    }
}

void led_strip_task(void *arg)
{
    (void)arg;

    settings_t s;
    settings_get(&s);
    uint32_t last_version = settings_get_version();

    render_white(&s);
    transmit_strip(s.led_count);

    bool signal_active = false;
    bool white_displayed = true;
    size_t signal_position = 0;
    TickType_t last_signal_tick = xTaskGetTickCount() - ms_ticks(s.timeout_ms);
    TickType_t last_animation_tick = 0;

    ESP_LOGI(TAG, "Sterownik gotowy: %u pikseli, DI=GPIO%d, sygnal=GPIO%d",
             s.led_count, LED_STRIP_GPIO, TURN_SIGNAL_GPIO);

    while (1) {
        /* Reload settings each iteration so HTTP-driven changes apply live. */
        settings_get(&s);
        const uint32_t version = settings_get_version();
        const bool settings_changed = (version != last_version);
        if (settings_changed) {
            last_version = version;
        }

        const TickType_t now = xTaskGetTickCount();
        const bool signal_level_high =
            (gpio_get_level(TURN_SIGNAL_GPIO) == 1) || (s.signal_override != 0);

        if (signal_level_high) {
            last_signal_tick = now;
            if (!signal_active) {
                signal_active = true;
                signal_position = 0;
                last_animation_tick = now - ms_ticks(s.signal_speed_ms);
                ESP_LOGI(TAG, "Kierunkowskaz HIGH");
            }

            if (now - last_animation_tick >= ms_ticks(s.signal_speed_ms)) {
                last_animation_tick = now;
                signal_position = (signal_position % s.led_count) + 1;
                render_signal(&s, signal_position);
                transmit_strip(s.led_count);
            }
            white_displayed = false;
        } else {
            if (signal_active) {
                signal_active = false;
                clear_strip(s.led_count);
                transmit_strip(s.led_count);
                ESP_LOGI(TAG, "Kierunkowskaz LOW - zgaszony");
            }

            if (settings_changed ||
                (!white_displayed &&
                 now - last_signal_tick >= ms_ticks(s.timeout_ms))) {
                render_white(&s);
                transmit_strip(s.led_count);
                white_displayed = true;
                ESP_LOGI(TAG, "Powrot do bieli po %u ms bez sygnalu", s.timeout_ms);
            }
        }

        vTaskDelay(ms_ticks(INPUT_POLL_MS));
    }
}
