// BAT2+ tank only. The ROM has loaded the second stage, but BSS, drivers and
// flash cache are not ready. Use inline S3 register operations only.
#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP32S3 || !defined(BOOTLOADER_BUILD)
#error "BAT2+ power hold belongs in the ESP32-S3 bootloader"
#endif
#include "hal/gpio_ll.h"

void bootloader_before_init(void)
{
    // Preload high before enabling the output. Q2 holds Q1 on independently
    // of SW1. Do not lock the pad: the application must be able to power off.
    gpio_ll_set_level(&GPIO, GPIO_NUM_1, 1);
    gpio_ll_matrix_out_default(&GPIO, GPIO_NUM_1);
    gpio_ll_func_sel(&GPIO, GPIO_NUM_1, PIN_FUNC_GPIO);
    gpio_ll_output_enable(&GPIO, GPIO_NUM_1);
}
