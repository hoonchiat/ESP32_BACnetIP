/*
 * rgb_led.c — onboard WS2812 RGB LED driven by a BACnet Analog Output.
 *
 * The WS2812 is a single addressable RGB pixel on one GPIO (CONFIG_BACNET_LED_GPIO,
 * GPIO8 on the ESP32-C6-DevKitC-1 / most C6 SuperMini boards). It is clocked by
 * the ESP-IDF RMT peripheral (built-in; no third-party component). Writes to the
 * configured AO's Present_Value (CONFIG_BACNET_LED_AO_INSTANCE) arrive via the
 * bacnet_objects output observer; the value (0..100) is mapped to a hue and
 * shown on the LED.
 */
#include "rgb_led.h"
#include "bacnet_objects.h"
#include "bacnet_apdu.h"            /* BACNET_OBJ_ANALOG_OUTPUT */
#include "sdkconfig.h"

#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#include "freertos/FreeRTOS.h"
#include "esp_log.h"

#include <math.h>

#define TAG            "rgb_led"
#define LED_GPIO       CONFIG_BACNET_LED_GPIO
#define LED_AO_INST    CONFIG_BACNET_LED_AO_INSTANCE
#define RMT_RES_HZ     10000000     /* 10 MHz -> 0.1 us per RMT tick */
#define LED_BRIGHTNESS 0.35f        /* cap V so a USB-powered board stays cool */

static rmt_channel_handle_t  s_chan;
static rmt_encoder_handle_t  s_encoder;

/* Push one GRB pixel (WS2812 wire order) out the RMT channel and wait for it. */
static void led_show(uint8_t r, uint8_t g, uint8_t b)
{
    if (!s_chan || !s_encoder) return;
    uint8_t grb[3] = { g, r, b };
    rmt_transmit_config_t tx = { .loop_count = 0 };
    rmt_transmit(s_chan, s_encoder, grb, sizeof(grb), &tx);
    rmt_tx_wait_all_done(s_chan, 100);
}

/* HSV (h in [0,360), s/v in [0,1]) -> 8-bit RGB. */
static void hsv_to_rgb(float h, float s, float v, uint8_t *r, uint8_t *g, uint8_t *b)
{
    float c  = v * s;
    float hp = h / 60.0f;
    float x  = c * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f));
    float r1 = 0, g1 = 0, b1 = 0;
    if      (hp < 1) { r1 = c; g1 = x; }
    else if (hp < 2) { r1 = x; g1 = c; }
    else if (hp < 3) { g1 = c; b1 = x; }
    else if (hp < 4) { g1 = x; b1 = c; }
    else if (hp < 5) { r1 = x; b1 = c; }
    else             { r1 = c; b1 = x; }
    float m = v - c;
    *r = (uint8_t)((r1 + m) * 255.0f + 0.5f);
    *g = (uint8_t)((g1 + m) * 255.0f + 0.5f);
    *b = (uint8_t)((b1 + m) * 255.0f + 0.5f);
}

/* bacnet_objects output observer: map AO<LED_AO_INST> Present_Value to colour. */
static void on_output_change(uint16_t type, uint32_t inst, float eff)
{
    if (type != BACNET_OBJ_ANALOG_OUTPUT || inst != (uint32_t)LED_AO_INST) return;

    float pct = eff;
    if (pct < 0.0f)   pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;

    float hue = pct * 3.6f;                 /* 0..100 -> 0..360 deg */
    uint8_t r, g, b;
    hsv_to_rgb(hue, 1.0f, LED_BRIGHTNESS, &r, &g, &b);
    led_show(r, g, b);
    ESP_LOGI(TAG, "AO-%u = %.1f -> hue %.0f -> RGB(%u,%u,%u)",
             (unsigned)inst, eff, hue, r, g, b);
}

void rgb_led_init(void)
{
    rmt_tx_channel_config_t cc = {
        .clk_src           = RMT_CLK_SRC_DEFAULT,
        .gpio_num          = LED_GPIO,
        .mem_block_symbols = 64,
        .resolution_hz     = RMT_RES_HZ,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&cc, &s_chan));

    /* WS2812 bit cells at 0.1 us/tick: '0' = 0.3us high + 0.9us low,
     *                                  '1' = 0.9us high + 0.3us low. */
    rmt_bytes_encoder_config_t ec = {
        .bit0  = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },
        .bit1  = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
        .flags = { .msb_first = 1 },
    };
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&ec, &s_encoder));
    ESP_ERROR_CHECK(rmt_enable(s_chan));

    led_show(0, 0, 0);                        /* start dark */
    bacnet_objects_set_output_observer(on_output_change);
    ESP_LOGI(TAG, "WS2812 on GPIO%d, driven by AO-%d (hue sweep, 0..100%%)",
             LED_GPIO, LED_AO_INST);
}
