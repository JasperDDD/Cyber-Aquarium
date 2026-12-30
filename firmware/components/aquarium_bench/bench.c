#include <inttypes.h>
#include <stdio.h>
#include "sdkconfig.h"
#include "aquarium_bench.h"
#include "aquarium_power.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_psram.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG || !CONFIG_SPIRAM_MODE_OCT || !CONFIG_ESPTOOLPY_FLASHSIZE_16MB
#error "Build R1.0 BAT2+ with firmware/bench.sh build and a separate sdkconfig"
#endif

static const char *TAG = "bench";
static TaskHandle_t main_task;
static bool ram_ok;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cal;

static void click(void)
{
    // Do not run display or I2C transactions in the power-key task.
    xTaskNotifyGive(main_task);
}

bool bench_psram_ok(void)
{
    return ram_ok;
}

static bool check_memory(void)
{
    // Larger than the S3 data cache. Only write to our own allocation.
    const size_t words = 128 * 1024 / sizeof(uint32_t);
    volatile uint32_t *p = heap_caps_malloc(words * sizeof(*p), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) return false;
    bool ok = true;
    for (unsigned pass = 0; pass < 2 && ok; pass++) {
        const uint32_t mask = pass ? 0x55aa55aa : 0xaa55aa55;
        for (size_t i = 0; i < words; ++i) p[i] = i ^ mask;
        for (size_t i = 0; i < words; ++i) {
            if (p[i] != (i ^ mask)) {
                ESP_LOGE(TAG, "PSRAM mismatch at word %u", (unsigned)i);
                ok = false;
                break;
            }
        }
    }
    heap_caps_free((void *)p);
    return ok;
}

static void adc_start(void)
{
    // GPIO3 = ADC1_CH2. R15 = 1 Mohm, R16 = 150 kohm. 4.2 V -> 548 mV.
    const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    const adc_oneshot_chan_cfg_t channel = {.atten = ADC_ATTEN_DB_0, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_oneshot_new_unit(&unit, &adc) != ESP_OK) return;
    if (adc_oneshot_config_channel(adc, ADC_CHANNEL_2, &channel) != ESP_OK) {
        adc_oneshot_del_unit(adc);
        adc = NULL;
        return;
    }
    const adc_cali_curve_fitting_config_t cfg = {
        .unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_2, .atten = channel.atten, .bitwidth = channel.bitwidth,
    };
    if (adc_cali_create_scheme_curve_fitting(&cfg, &cal) != ESP_OK) cal = NULL;
}

static void report_adc(void)
{
    int sum = 0, raw, mv;
    for (int n = 0; n < 17; ++n) {
        if (!adc || adc_oneshot_read(adc, ADC_CHANNEL_2, &raw) != ESP_OK) {
            ESP_LOGW(TAG, "BAT_ADC unavailable");
            return;
        }
        if (n) sum += raw;
        vTaskDelay(1);
    }
    raw = (sum + 8) / 16;
    if (cal && adc_cali_raw_to_voltage(cal, raw, &mv) == ESP_OK) {
        ESP_LOGI(TAG, "BAT_ADC raw=%d pin=%d mV VBAT_est=%d mV (compare TP1, not charge state)",
                 raw, mv, (mv * 23 + 1) / 3);
    } else {
        ESP_LOGW(TAG, "BAT_ADC raw=%d calibration unavailable", raw);
    }
}

void bench_run(const char *board, unsigned idle_ms, const char *help, bench_command_t command)
{
    main_task = xTaskGetCurrentTaskHandle();
    aquarium_power_start(idle_ms, click, NULL);
    usb_serial_jtag_driver_config_t cfg = {.tx_buffer_size = 2048, .rx_buffer_size = 256};
    bool console = usb_serial_jtag_driver_install(&cfg) == ESP_OK;
    if (console) usb_serial_jtag_vfs_use_driver();
    else ESP_LOGE(TAG, "USB input disabled; SW1 still available");
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    uint32_t flash = 0;
    bool flash_ok = esp_flash_get_physical_size(NULL, &flash) == ESP_OK && flash == 16 * 1024 * 1024;
    size_t psram = esp_psram_is_initialized() ? esp_psram_get_size() : 0;
    ram_ok = psram == 8 * 1024 * 1024 && check_memory();
    adc_start();
    ESP_LOGI(TAG, "ESP32-S3 " MACSTR " reset=%d idle_ms=%u", MAC2STR(mac), esp_reset_reason(), idle_ms);
    const uint32_t boot_id = esp_random();
    int64_t next = 0;
    char c = '?';
    for (;;) {
        if (c == '?' || esp_timer_get_time() >= next) {
            ESP_LOGI(TAG, "BAT2+ %s HOLD=%d Flash=%" PRIu32 "MiB:%s PSRAM=%uMiB:%s "
                     "uptime=%llds SW1=%s boot=%08" PRIx32,
                     board, aquarium_power_held(), flash >> 20, flash_ok ? "OK" : "FAIL",
                     (unsigned)(psram >> 20), ram_ok ? "RW_OK" : "FAIL", esp_timer_get_time() / 1000000,
                     aquarium_power_key_up() ? "UP" : "DOWN", boot_id);
            if (c == '?') {
                ESP_LOGI(TAG, "? status | d/SW1 display | %s", help);
                report_adc();
            }
            next = esp_timer_get_time() + 5000000;
        }
        if (c && c != '?' && c != '\r' && c != '\n') {
            esp_err_t err = command(c);
            if (err != ESP_OK) ESP_LOGW(TAG, "command %c: %s", c, esp_err_to_name(err));
        }
        c = 0;
        if (ulTaskNotifyTake(pdFALSE, 0)) c = 'd';
        else if (console) usb_serial_jtag_read_bytes(&c, 1, pdMS_TO_TICKS(40));
        else vTaskDelay(pdMS_TO_TICKS(40));
    }
}
