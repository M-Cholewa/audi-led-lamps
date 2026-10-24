#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_STRIP_GPIO GPIO_NUM_17
#define MODE_BUTTON_GPIO GPIO_NUM_18
#define LED_COUNT 30
#define LED_BRIGHTNESS 24
#define RMT_RESOLUTION_HZ 10000000
#define BUTTON_POLL_MS 10
#define BUTTON_DEBOUNCE_SAMPLES 3
#define COLOR_INTERVAL_MS 1000
#define SIGNAL_STEP_MS 25
#define SIGNAL_PAUSE_MS 200

static uint8_t led_data[LED_COUNT * 4];

typedef enum {
    MODE_COLOR_CYCLE,
    MODE_FULL_WHITE,
    MODE_TURN_SIGNAL,
    MODE_COUNT,
} led_mode_t;

static const rmt_symbol_word_t ws2814_bit0 = {
    .duration0 = 3,
    .level0 = 1,
    .duration1 = 9,
    .level1 = 0,
};

static const rmt_symbol_word_t ws2814_bit1 = {
    .duration0 = 6,
    .level0 = 1,
    .duration1 = 6,
    .level1 = 0,
};

static void set_pixel_rgbw(size_t pixel, uint8_t red, uint8_t green,
                           uint8_t blue, uint8_t white)
{
    const size_t offset = pixel * 4;

    // Strip channel order: W,R,B,G.
    led_data[offset] = white;
    led_data[offset + 1] = red;
    led_data[offset + 2] = blue;
    led_data[offset + 3] = green;
}

static void fill_strip_rgbw(uint8_t red, uint8_t green, uint8_t blue, uint8_t white)
{
    for (size_t i = 0; i < LED_COUNT; i++) {
        set_pixel_rgbw(i, red, green, blue, white);
    }
}

static void transmit_strip(rmt_channel_handle_t tx_channel, rmt_encoder_handle_t encoder,
                          const rmt_transmit_config_t *transmit_config)
{
    ESP_ERROR_CHECK(rmt_transmit(tx_channel, encoder, led_data, sizeof(led_data),
                                 transmit_config));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(tx_channel, -1));
}

static bool mode_button_pressed(void)
{
    static int last_level = 1;
    static int stable_level = 1;
    static uint8_t stable_samples = 0;
    const int level = gpio_get_level(MODE_BUTTON_GPIO);

    if (level != last_level) {
        last_level = level;
        stable_samples = 0;
        return false;
    }

    if (stable_samples < BUTTON_DEBOUNCE_SAMPLES) {
        stable_samples++;
    }
    if (stable_samples == BUTTON_DEBOUNCE_SAMPLES && stable_level != level) {
        stable_level = level;
        return level == 0;
    }
    return false;
}

void app_main(void)
{
    const gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << MODE_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button_config));

    const rmt_tx_channel_config_t tx_channel_config = {
        .gpio_num = LED_STRIP_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = 64,
        .trans_queue_depth = 1,
    };
    rmt_channel_handle_t tx_channel = NULL;
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_channel_config, &tx_channel));

    const rmt_bytes_encoder_config_t encoder_config = {
        .bit0 = ws2814_bit0,
        .bit1 = ws2814_bit1,
        .flags.msb_first = 1,
    };
    rmt_encoder_handle_t encoder = NULL;
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&encoder_config, &encoder));
    ESP_ERROR_CHECK(rmt_enable(tx_channel));

    const rmt_transmit_config_t transmit_config = {
        .loop_count = 0,
        .flags.eot_level = 0,
    };

    static const struct {
        uint8_t green;
        uint8_t red;
        uint8_t blue;
        uint8_t white;
        const char *name;
    } colors[] = {
        { 0, LED_BRIGHTNESS, 0, 0, "red" },
        { LED_BRIGHTNESS, 0, 0, 0, "green" },
        { 0, 0, LED_BRIGHTNESS, 0, "blue" },
        { 0, 0, 0, LED_BRIGHTNESS, "white" },
        { 0, 0, 0, 0, "off" },
    };

    printf("WS2814: %d pikseli, DI na GPIO%d (XIAO D7); przycisk trybu: GPIO%d do GND\n",
           LED_COUNT, LED_STRIP_GPIO, MODE_BUTTON_GPIO);
    printf("Tryby: zmiana kolorow, pelna biel, plywajacy kierunkowskaz.\n");

    led_mode_t mode = MODE_COLOR_CYCLE;
    bool render_now = true;
    size_t color_index = 0;
    size_t signal_position = 0;
    bool signal_pause = false;
    TickType_t last_update = xTaskGetTickCount();

    while (1) {
        const TickType_t now = xTaskGetTickCount();

        if (mode_button_pressed()) {
            mode = (mode + 1) % MODE_COUNT;
            render_now = true;
            color_index = 0;
            signal_position = 0;
            signal_pause = false;
            last_update = now;
            printf("Zmieniono tryb: %d\n", mode + 1);
        }

        if (mode == MODE_COLOR_CYCLE &&
            (render_now || now - last_update >= pdMS_TO_TICKS(COLOR_INTERVAL_MS))) {
            const size_t color_count = sizeof(colors) / sizeof(colors[0]);
            const size_t i = color_index++ % color_count;
            fill_strip_rgbw(colors[i].red, colors[i].green, colors[i].blue, colors[i].white);
            transmit_strip(tx_channel, encoder, &transmit_config);
            printf("Tryb kolorow: %s\n", colors[i].name);
            last_update = now;
            render_now = false;
        } else if (mode == MODE_FULL_WHITE && render_now) {
            fill_strip_rgbw(0, 0, 0, UINT8_MAX);
            transmit_strip(tx_channel, encoder, &transmit_config);
            printf("Tryb pelnej bieli (100%%)\n");
            render_now = false;
        } else if (mode == MODE_TURN_SIGNAL &&
                   (render_now || now - last_update >= pdMS_TO_TICKS(
                       signal_pause ? SIGNAL_PAUSE_MS : SIGNAL_STEP_MS))) {
            if (signal_pause) {
                signal_pause = false;
                signal_position = 0;
            } else if (signal_position < LED_COUNT) {
                signal_position++;
            } else {
                signal_pause = true;
            }

            for (size_t i = 0; i < LED_COUNT; i++) {
                const bool lit = !signal_pause && i < signal_position;
                set_pixel_rgbw(i, lit ? UINT8_MAX : 0, lit ? 64 : 0, 0, 0);
            }
            transmit_strip(tx_channel, encoder, &transmit_config);
            if (signal_position == LED_COUNT && !signal_pause) {
                signal_pause = true;
            }
            last_update = now;
            render_now = false;
        }

        vTaskDelay(pdMS_TO_TICKS(BUTTON_POLL_MS));
    }
}
