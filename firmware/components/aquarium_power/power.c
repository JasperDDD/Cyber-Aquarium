#include "aquarium_power.h"
#include "key.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define POWER_HOLD GPIO_NUM_1
#define POWER_KEY_N GPIO_NUM_44
static const char *TAG = "power";
static power_key_t key;
static aquarium_power_hook_t on_click, on_stop, on_release_to_stop;

static void key_task(void *arg)
{
    for (;;) {
        const uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
        switch (power_key_step(&key, ms, !gpio_get_level(POWER_KEY_N))) {
        case KEY_CLICK:
            ESP_LOGI(TAG, "short press");
            if (on_click) on_click();
            break;
        case KEY_RELEASE_TO_STOP:
            ESP_LOGI(TAG, "release to power off");
            if (on_release_to_stop) on_release_to_stop();
            break;
        case KEY_STOP:
            if (on_stop) on_stop();
            ESP_LOGI(TAG, "power off: %s", key.pending ? "button" : "idle");
            ESP_ERROR_CHECK(gpio_set_level(POWER_HOLD, 0));
            vTaskDelete(NULL);
            return;
        case KEY_NONE:
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(10) + (pdMS_TO_TICKS(10) == 0));
    }
}

void aquarium_power_start(uint32_t idle_ms, aquarium_power_hook_t click,
                          aquarium_power_hook_t before_off)
{
    // Preserve the tank bootloader's high level. Also works on first takeover.
    ESP_ERROR_CHECK(gpio_set_level(POWER_HOLD, 1));
    ESP_ERROR_CHECK(gpio_set_direction(POWER_HOLD, GPIO_MODE_INPUT_OUTPUT));
    gpio_config_t input = {
        .pin_bit_mask = 1ULL << POWER_KEY_N,
        .mode = GPIO_MODE_INPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&input));
    key = (power_key_t){.timeout_ms = idle_ms};
    on_click = click;
    on_stop = before_off;
    ESP_LOGI(TAG, "GPIO1=%d GPIO44=%d", aquarium_power_held(), aquarium_power_key_up());
    ESP_ERROR_CHECK(xTaskCreate(key_task, "power_key", 3072, NULL, 4, NULL) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
}

void aquarium_power_set_release_hook(aquarium_power_hook_t hook)
{
    on_release_to_stop = hook;
}

bool aquarium_power_held(void)
{
    return gpio_get_level(POWER_HOLD) != 0;
}

bool aquarium_power_key_up(void)
{
    return gpio_get_level(POWER_KEY_N) != 0;
}
