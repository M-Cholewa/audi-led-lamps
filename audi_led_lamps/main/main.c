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
#define TURN_SIGNAL_GPIO GPIO_NUM_20
#define LED_COUNT 30
#define RMT_RESOLUTION_HZ 10000000
#define INPUT_POLL_MS 5
#define SIGNAL_STEP_MS 15
#define SIGNAL_TIMEOUT_MS 1500
#define SIGNAL_GREEN_LEVEL 32

static uint8_t led_data[LED_COUNT * 4];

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

void app_main(void)
{
    const gpio_config_t signal_input_config = {
        .pin_bit_mask = 1ULL << TURN_SIGNAL_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&signal_input_config));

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

    printf("WS2814: %d pikseli, DI na GPIO%d (XIAO D7); sygnal kierunkowskazu: GPIO%d HIGH\n",
           LED_COUNT, LED_STRIP_GPIO, TURN_SIGNAL_GPIO);
    printf("Stan spoczynkowy: pelna biel; powrot do bieli po %d ms bez sygnalu.\n",
           SIGNAL_TIMEOUT_MS);

    fill_strip_rgbw(0, 0, 0, UINT8_MAX);
    transmit_strip(tx_channel, encoder, &transmit_config);

    bool signal_active = false;
    bool white_displayed = true;
    size_t signal_position = 0;
    TickType_t last_signal_tick = xTaskGetTickCount() - pdMS_TO_TICKS(SIGNAL_TIMEOUT_MS);
    TickType_t last_animation_tick = 0;

    while (1) {
        const TickType_t now = xTaskGetTickCount();
        const bool signal_level_high = gpio_get_level(TURN_SIGNAL_GPIO) == 1;

        if (signal_level_high) {
            last_signal_tick = now;
            if (!signal_active) {
                signal_active = true;
                signal_position = 0;
                last_animation_tick = now - pdMS_TO_TICKS(SIGNAL_STEP_MS);
                printf("Sygnal kierunkowskazu HIGH\n");
            }

            if (now - last_animation_tick >= pdMS_TO_TICKS(SIGNAL_STEP_MS)) {
                signal_position = (signal_position % LED_COUNT) + 1;
                last_animation_tick = now;
                for (size_t i = 0; i < LED_COUNT; i++) {
                    const bool lit = i < signal_position;
                    set_pixel_rgbw(i, lit ? UINT8_MAX : 0,
                                   lit ? SIGNAL_GREEN_LEVEL : 0, 0, 0);
                }
                transmit_strip(tx_channel, encoder, &transmit_config);
            }
            white_displayed = false;
        } else {
            if (signal_active) {
                signal_active = false;
                fill_strip_rgbw(0, 0, 0, 0);
                transmit_strip(tx_channel, encoder, &transmit_config);
                printf("Sygnal LOW - kierunkowskaz zgaszony\n");
            }

            if (!white_displayed &&
                now - last_signal_tick >= pdMS_TO_TICKS(SIGNAL_TIMEOUT_MS)) {
                fill_strip_rgbw(0, 0, 0, UINT8_MAX);
                transmit_strip(tx_channel, encoder, &transmit_config);
                white_displayed = true;
                printf("Brak impulsow - powrot do pelnej bieli\n");
            }
        }

        vTaskDelay(pdMS_TO_TICKS(INPUT_POLL_MS));
    }
}
