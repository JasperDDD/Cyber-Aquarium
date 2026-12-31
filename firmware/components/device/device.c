#include "device.h"
#include "aquarium_power.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_psram.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
#include <stdlib.h>
#ifdef AQUARIUM_LOCAL_OTA
#include "local.h"
#include "freertos/semphr.h"
#endif

static const char *TAG = "product";
static nvs_handle_t config;
static atomic_bool stop, maintenance, ready, clicked;
static atomic_int lens = 50;
static uint8_t mac[6];
#ifndef AQUARIUM_LOCAL_OTA
static const uint8_t channel = 6;
#endif
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cal;
static esp_err_t adc_setup_error;

static void adc_init(void) {
    adc_oneshot_unit_init_cfg_t u = {.unit_id = ADC_UNIT_1};
    adc_oneshot_chan_cfg_t c = {.atten = ADC_ATTEN_DB_0, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_cali_curve_fitting_config_t f = {
        .unit_id = ADC_UNIT_1, .chan = ADC_CHANNEL_2, .atten = c.atten, .bitwidth = c.bitwidth};
    adc_setup_error = adc_oneshot_new_unit(&u, &adc);
    if (adc_setup_error == ESP_OK)
        adc_setup_error = adc_oneshot_config_channel(adc, ADC_CHANNEL_2, &c);
    if (adc_setup_error == ESP_OK)
        adc_setup_error = adc_cali_create_scheme_curve_fitting(&f, &cal);
}
#ifdef AQUARIUM_LOCAL_OTA
static BatteryBurst battery_read(void) {
    BatteryBurst g = {0};
    if (!cal) {
        g.error = "setup";
        g.code = adc_setup_error;
        return g;
    }
    int pin[BAT_BURST], raw[BAT_OVERSAMPLE];
    for (unsigned i=0; i<BAT_BURST; ++i) {
        for (unsigned j=0; j<BAT_OVERSAMPLE; ++j) {
            g.code = adc_oneshot_read(adc, ADC_CHANNEL_2, &raw[j]);
            if (g.code != ESP_OK) {
                g.error = "read";
                return g;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        int mean = battery_trimmed_mean(raw);
        if (!i || (unsigned)raw[0] < g.raw_min) g.raw_min = raw[0];
        if (!i || (unsigned)raw[BAT_OVERSAMPLE-1] > g.raw_max)
            g.raw_max = raw[BAT_OVERSAMPLE-1];
        g.code = adc_cali_raw_to_voltage(cal, mean, &pin[i]);
        if (g.code != ESP_OK) {
            g.error = "calibration";
            return g;
        }
    }
    g.code = adc_cali_raw_to_voltage(cal, g.raw_min, &g.unfiltered_min);
    if (g.code == ESP_OK)
        g.code = adc_cali_raw_to_voltage(cal, g.raw_max, &g.unfiltered_max);
    if (g.code != ESP_OK) {
        g.error = "calibration";
        return g;
    }
    battery_reduce(&g, pin);
    return g;
}
#else
static int battery_mv(void) {
    int raw = 0, v = 0, sum = 0;
    if (!cal)
        return -1;
    for (int i = 0; i < 12; i++) {
        if (adc_oneshot_read(adc, ADC_CHANNEL_2, &raw) != ESP_OK)
            return -1;
        sum += raw;
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    // R15 = 1 MΩ, R16 = 150 kΩ, GPIO3 = ADC1 channel 2.
    return adc_cali_raw_to_voltage(cal, sum / 12, &v) == ESP_OK ? (v * 23 + 1) / 3 : -1;
}
#endif
static void click(void) {
    clicked = true;
}
#if defined(AQUARIUM_D395_TEST) || defined(AQUARIUM_LOCAL_OTA)
bool device_take_display_click(void) { return atomic_exchange(&clicked, false); }
#endif
#ifdef AQUARIUM_LOCAL_OTA
static void (*before_stop_cb)(void);
static void (*release_to_stop_cb)(void);
void device_before_stop_handler(void (*cb)(void)) {
    before_stop_cb = cb;
}
void device_release_to_stop_handler(void (*cb)(void)) {
    release_to_stop_cb = cb;
}
static void on_release_to_stop(void) {
    if (release_to_stop_cb && ready && !maintenance && !stop && !device_battery().critical) {
        release_to_stop_cb();
    }
}
#endif
#ifdef AQUARIUM_LOCAL_OTA
static portMUX_TYPE prefs_lock = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t writer;
static TankSettings prefs;
static atomic_bool prefs_dirty;
static atomic_uint prefs_dirty_at;
static void flush_prefs_nvs(void);
#endif
static void stopping(void) {
#ifdef AQUARIUM_LOCAL_OTA
    if (!maintenance && !device_battery().critical) flush_prefs_nvs();
    if (before_stop_cb && ready && !maintenance && !device_battery().critical) {
        before_stop_cb();
    }
#endif
    stop = true;
#ifdef AQUARIUM_LOCAL_OTA
    while (maintenance) vTaskDelay(pdMS_TO_TICKS(25));
#endif
    vTaskDelay(pdMS_TO_TICKS(80));
}
#ifdef AQUARIUM_LOCAL_OTA
TankSettings device_settings(void) {
    portENTER_CRITICAL(&prefs_lock);
    TankSettings p=prefs;
    portEXIT_CRITICAL(&prefs_lock);
    return p;
}
bool device_key_held(void) { return !aquarium_power_key_up(); }
void device_save_settings_debounced(OutputCommand cmd, unsigned value) {
    portENTER_CRITICAL(&prefs_lock);
    TankSettings next = prefs;
    bool changed = settings_change(&next, cmd, value) && memcmp(&prefs, &next, sizeof(next)) != 0;
    if (changed) prefs = next;
    portEXIT_CRITICAL(&prefs_lock);
    if (changed) {
        prefs_dirty_at = millis();
        prefs_dirty = true;
    }
}
static void flush_prefs_nvs(void) {
    if (!prefs_dirty || !writer) return;
    if (!xSemaphoreTake(writer, pdMS_TO_TICKS(200))) return;
    if (prefs_dirty && !stop && !maintenance) {
        TankSettings snap = device_settings();
        snap.fixed = 0; // never boot frozen on static IP screen
        prefs_dirty = false;
        if (nvs_set_blob(config, "prefs", &snap, sizeof(snap)) == ESP_OK &&
            nvs_commit(config) == ESP_OK) {
            ESP_LOGI(TAG, "persisted prefs: duty=%u theme=%u lens=%u bold=%u thoughts=%u vol=%u ap_auto=%u",
                     snap.duty, snap.theme, snap.lens, snap.bold, snap.thoughts, snap.volume, snap.ap_auto);
        }
    }
    xSemaphoreGive(writer);
}
esp_err_t device_configure(OutputCommand cmd, unsigned value) {
    if (!xSemaphoreTake(writer, pdMS_TO_TICKS(300))) return ESP_ERR_INVALID_STATE;
    TankSettings old=device_settings(), next=old;
    esp_err_t err=ESP_OK;
    if (stop || maintenance) err=ESP_ERR_INVALID_STATE;
    else if (!settings_change(&next,cmd,value)) err=ESP_ERR_INVALID_ARG;
    else if (memcmp(&old,&next,sizeof(next))) {
        err=nvs_set_blob(config,"prefs",&next,sizeof(next));
        if (err==ESP_OK) err=nvs_commit(config);
        if (err==ESP_OK) {
            portENTER_CRITICAL(&prefs_lock);
            prefs=next;
            portEXIT_CRITICAL(&prefs_lock);
        }
    }
    xSemaphoreGive(writer);
    return err;
}
// Only console_task samples the high-impedance input. Neither the HTTP
// handler nor the display timer should block on ADC conversions.
static portMUX_TYPE battery_lock = portMUX_INITIALIZER_UNLOCKED;
static BatteryStatus latest_battery = {.sampling = true};
static bool (*start_warning)(void);
void device_battery_warning_handler(bool (*start)(void)) {
    start_warning = start;
}
BatteryStatus device_battery(void) {
    portENTER_CRITICAL(&battery_lock);
    BatteryStatus s = latest_battery;
    portEXIT_CRITICAL(&battery_lock);
    if (millis() - s.sampled_at > BAT_MAX_GAP_MS) {
        s.mv = s.estimate_mv = 0;
        s.critical = false;
        s.sampling = true;
        s.reason = "stale";
        s.warn_due = false;
        s.warn_wait_s = 0;
    }
    return s;
}
bool device_battery_low(void) {
    return device_battery().low;
}
bool device_can_mix(void) {
    BatteryStatus b=device_battery();
    return !b.low && b.mv>=BAT_RECOVER_MV && b.mv<=4300;
}
static void poll_battery(uint32_t now) {
    static BatteryMonitor b;
    static uint32_t last_start;
    if (stop || now - last_start < 1000) return;
    last_start = now;
    BatteryBurst g = battery_read();
    battery_record(&b, millis(), g);
    if (b.status.warn_due && ready && !maintenance && !stop && aquarium_power_key_up() &&
        start_warning && start_warning())
        battery_warning_started(&b, millis());
    portENTER_CRITICAL(&battery_lock);
    latest_battery = b.status;
    portEXIT_CRITICAL(&battery_lock);
    if (ready && !maintenance && aquarium_power_key_up() &&
        battery_shutdown_due(b.status, millis())) {
        ESP_LOGW(TAG, "sustained low battery %d mV, powering off", b.status.mv);
        stopping();
        ESP_ERROR_CHECK(gpio_set_level(GPIO_NUM_1, 0));
    }
}
bool device_is_ready(void) { return ready; }
bool local_web_begin(void) {
    if (!ready || stop || atomic_exchange(&maintenance, true)) return false;
    vTaskDelay(pdMS_TO_TICKS(200));
    if (!stop) return true;
    maintenance = false;
    return false;
}
void local_web_end(void) {
    maintenance = false;
}
#endif
bool device_stopping(void) { return stop; }
bool device_maintenance(void) { return maintenance; }
int device_lens(void) { return lens; }
static void init_radio(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    assert(sta);
    wifi_init_config_t wc = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wc));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
#ifdef AQUARIUM_LOCAL_OTA
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    local_radio(sta, mac);
#else
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
#endif
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
#ifndef AQUARIUM_LOCAL_OTA
    ESP_ERROR_CHECK(esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE));
#endif
}
static void status(void) {
#ifdef AQUARIUM_LOCAL_OTA
    int mv = device_battery().mv;
    if (!mv) mv = -1;
#else
    int mv = battery_mv();
#endif
    ESP_LOGI(TAG,
             "BAT2+ tank HOLD=%d product MAC=" MACSTR
             " ready=%d lens=%d VBAT_est=%dmV SW1=%s",
             aquarium_power_held(), MAC2STR(mac), (int)ready, (int)lens, mv,
             aquarium_power_key_up() ? "UP" : "DOWN");
#ifdef AQUARIUM_LOCAL_OTA
    local_log_status();
#endif
}
#ifndef AQUARIUM_LOCAL_OTA
static bool hex(const char *text, uint8_t *out, size_t n) {
    if (!text || strlen(text) != 2 * n)
        return false;
    for (size_t i = 0; i < 2 * n; i++) {
        char c = text[i];
        int val = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (val < 0)
            return false;
        if (i % 2)
            out[i / 2] |= val;
        else
            out[i / 2] = val << 4;
    }
    return true;
}
static bool save(const char *name, const void *data, size_t len) {
    return nvs_set_blob(config, name, data, len) == ESP_OK && nvs_commit(config) == ESP_OK;
}
#endif
static void change_view(int value) {
    if (nvs_set_i32(config, "lens", value) == ESP_OK && nvs_commit(config) == ESP_OK) {
        lens = value;
        ESP_LOGI(TAG, "saved lens=%d", value);
    }
}
static void parse(char *line) {
    if (!strcmp(line, "?")) {
        status();
        return;
    }
#ifdef AQUARIUM_LOCAL_OTA
    if (!strcmp(line, "LOCALINFO")) {
        local_print_access();
        return;
#else
    if (!strncmp(line, "NET ", 4)) {
        UpdateConfig u = {0};
        if (hex(line + 4, (uint8_t *)&u, sizeof(u)) && u.ssid[0] && !u.ssid[32] && !u.password[64] &&
            !u.url[192] && !strncmp(u.url, "https://", 8) && save("network", &u, sizeof(u))) {
            ESP_LOGI(TAG, "NET saved");
            return;
        }
    } else if (!strcmp(line, "UPDATE")) {
        UpdateConfig u;
        size_t n = sizeof(u);
        int mv = battery_mv();
        if (mv < 3650 || mv > 4300) {
            ESP_LOGW(TAG, "check stable external power and battery before update");
            return;
        }
        if (ready && nvs_get_blob(config, "network", &u, &n) == ESP_OK && n == sizeof(u)) {
            maintenance = true;
            vTaskDelay(pdMS_TO_TICKS(500));
            run_update(&u);
            esp_wifi_disconnect();
            vTaskDelay(pdMS_TO_TICKS(400));
            esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
            maintenance = false;
            return;
        }
#endif
    } else if (!strcmp(line, "VIEW")) {
        change_view(lens == 50 ? 60 : 50);
        return;
    }
    ESP_LOGW(TAG, "unsupported command or invalid settings");
}
static void console_task(void *unused) {
    static char line[900];
    size_t pos = 0;
    bool invalid = false;
    uint32_t report = millis();
    for (;;) {
        char data[96];
        int n = usb_serial_jtag_read_bytes(data, sizeof(data), pdMS_TO_TICKS(50));
        for (int i = 0; i < n; i++) {
            char c = data[i];
            if (c == '\n' || c == '\r') {
                line[pos] = 0;
                if (pos && !invalid) {
                    parse(line);
                }
                memset(line, 0, sizeof(line));
                invalid = false;
                pos = 0;
            } else if (pos < sizeof(line) - 1)
                line[pos++] = c;
            else
                invalid = true;
        }
#if !defined(AQUARIUM_D395_TEST) && !defined(AQUARIUM_LOCAL_OTA)
        if (atomic_exchange(&clicked, false)) {
            static uint32_t first;
            static unsigned clicks;
            if (delta(millis(), first) > 1500 || clicks == 0) {
                clicks = 0;
                first = millis();
            }
            if (++clicks == 3) {
                clicks = 0;
                parse("UPDATE");
            } else
                status();
        }
#endif
        uint32_t now = millis();
#ifdef AQUARIUM_LOCAL_OTA
        if (prefs_dirty && !stop && !maintenance && now - prefs_dirty_at >= 2000) {
            flush_prefs_nvs();
        }
        local_poll();
        poll_battery(now);
#endif
        if (delta(now, report) >= 5000) {
            report = now;
            status();
        }
    }
}
void device_start(void) {
#ifdef AQUARIUM_LOCAL_OTA
    aquarium_power_set_release_hook(on_release_to_stop);
#endif
    aquarium_power_start(0, click, stopping);
    usb_serial_jtag_driver_config_t usb = {.tx_buffer_size = 2048, .rx_buffer_size = 2048};
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    usb_serial_jtag_vfs_use_driver();
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_open("aquarium", NVS_READWRITE, &config));
#ifdef AQUARIUM_LOCAL_OTA
    writer=xSemaphoreCreateMutex();
    assert(writer);
    size_t bytes=sizeof(prefs);
    if (nvs_get_blob(config,"prefs",&prefs,&bytes)!=ESP_OK || bytes!=sizeof(prefs) ||
        !settings_valid(prefs)) prefs=tank_defaults();
    prefs.fixed = 0;
#endif
    int32_t v;
    if (nvs_get_i32(config, "lens", &v) == ESP_OK && (v == 50 || v == 60))
        lens = v;
    adc_init();
    init_radio();
    status();
    BaseType_t ok = xTaskCreate(console_task, "console", 12288, NULL, 3, NULL);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
void device_ready(bool healthy) {
    bool ok = healthy && esp_psram_get_size() == 8 * 1024 * 1024;
#ifdef AQUARIUM_LOCAL_OTA
    bool server_ok = local_start();
    ok = ok && server_ok && aquarium_power_held();
#endif
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
        st == ESP_OTA_IMG_PENDING_VERIFY) {
        if (ok)
            ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
        else
            esp_ota_mark_app_invalid_rollback_and_reboot();
    }
    ready = ok;
    status();
}
