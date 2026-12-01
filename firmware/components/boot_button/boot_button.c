/*
 * boot_button.c — onboard BOOT button published as BACnet points.
 *
 * The BOOT button on the ESP32-C6 is GPIO9 (CONFIG_BACNET_BUTTON_GPIO), active
 * low with an internal pull-up. A polling task debounces it (~30 ms) and, on
 * each debounced change, publishes:
 *   - BI-<CONFIG_BACNET_BUTTON_BI_INSTANCE>.Present_Value = 1 while pressed, 0 released
 *   - AI-<CONFIG_BACNET_BUTTON_AI_INSTANCE>.Present_Value = running press count
 * through bacnet_objects_sim_set() (the firmware hook for driving inputs).
 */
#include "boot_button.h"
#include "bacnet_objects.h"
#include "bacnet_apdu.h"            /* BACNET_OBJ_BINARY_INPUT / ANALOG_INPUT */
#include "sdkconfig.h"

#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define TAG          "boot_button"
#define BTN_GPIO     CONFIG_BACNET_BUTTON_GPIO
#define BI_INST      CONFIG_BACNET_BUTTON_BI_INSTANCE
#define AI_INST      CONFIG_BACNET_BUTTON_AI_INSTANCE
#define POLL_MS      10
#define DEBOUNCE_TICKS 3            /* consecutive stable reads (~30 ms) to commit */

static void button_task(void *arg)
{
    (void)arg;
    uint32_t count  = 0;
    int      stable = 1;            /* 1 = released (pull-up high) */
    int      prev   = 1;
    int      cnt    = 0;

    /* Seed the points to a known state now that the object store exists. */
    bacnet_objects_sim_set(BACNET_OBJ_BINARY_INPUT, BI_INST, 0.0f);
    bacnet_objects_sim_set(BACNET_OBJ_ANALOG_INPUT, AI_INST, 0.0f);
    ESP_LOGI(TAG, "BOOT button on GPIO%d -> BI-%d (state) + AI-%d (press count)",
             BTN_GPIO, BI_INST, AI_INST);

    for (;;) {
        int lvl = gpio_get_level((gpio_num_t)BTN_GPIO);
        cnt = (lvl == prev) ? (cnt < 1000 ? cnt + 1 : cnt) : 0;
        prev = lvl;

        if (cnt == DEBOUNCE_TICKS && lvl != stable) {   /* debounced edge */
            stable = lvl;
            bool pressed = (stable == 0);               /* active low */
            bacnet_objects_sim_set(BACNET_OBJ_BINARY_INPUT, BI_INST,
                                   pressed ? 1.0f : 0.0f);
            if (pressed) {
                count++;
                bacnet_objects_sim_set(BACNET_OBJ_ANALOG_INPUT, AI_INST,
                                       (float)count);
                ESP_LOGI(TAG, "press #%lu  ->  BI-%d=1, AI-%d=%lu",
                         (unsigned long)count, BI_INST, AI_INST,
                         (unsigned long)count);
            } else {
                ESP_LOGI(TAG, "release    ->  BI-%d=0", BI_INST);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

void boot_button_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << BTN_GPIO,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));

    if (xTaskCreate(button_task, "boot_btn", 3072, NULL, 5, NULL) != pdPASS)
        ESP_LOGE(TAG, "failed to start button task");
}
