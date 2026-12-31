#pragma once
#include "aq.h"
#include "esp_timer.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

typedef struct {
    char ssid[33], password[65], url[193];
    uint8_t key[91];
} UpdateConfig;
static inline uint32_t millis(void) { return esp_timer_get_time() / 1000; }
void device_start(void);
void device_ready(bool healthy);
bool device_stopping(void);
bool device_maintenance(void);
#if defined(AQUARIUM_D395_TEST) || defined(AQUARIUM_LOCAL_OTA)
bool device_take_display_click(void);
#endif
int device_lens(void);
void run_update(const UpdateConfig *);
#ifdef AQUARIUM_LOCAL_OTA
#include "tank_settings.h"
TankSettings device_settings(void);
esp_err_t device_configure(OutputCommand cmd, unsigned value);
void device_save_settings_debounced(OutputCommand cmd, unsigned value);
bool device_key_held(void);
bool device_can_mix(void);
void local_wake_ap(void);
bool local_ap_active(void);
void local_confirm_reset(void);
typedef struct {
    unsigned frames, syncs, light_ms, tones, duty, starts, gaps, volume, warnings;
    unsigned effects_sent, action, fps, limit_ms;
    unsigned animation_frames, animation_tick, animation_skips;
    unsigned target, theme, lens_mm, max_fill_us, slow_blocks;
    unsigned bgm_track, bgm_tracks;
    bool reef_ready;
    bool bold, fixed, thoughts, bgm_wanted, bgm_playing;
    bool light_on, scanning, panel_error, audio_active, audio_error, drawing, reading, still;
} OutputStatus;
void local_display_address(char *out, size_t capacity);
void local_outputs(esp_err_t (*command)(OutputCommand, unsigned), OutputStatus (*status_fn)(void));
void local_asset_hooks(void (*prepare)(uint8_t role), bool (*reload)(uint8_t role),
                       bool (*validate)(uint8_t, const uint8_t *, size_t));
bool local_web_begin(void);
void local_web_end(void);
bool device_is_ready(void);
bool device_battery_low(void);
// Register before device_start. Called at most once per new battery sample.
void device_battery_warning_handler(bool (*start)(void));
// Optional shutdown animation hook called before power latch drops (skipped on critical battery/OTA).
void device_before_stop_handler(void (*cb)(void));
// Optional visual cue hook fired when SW1 has been held >= 2 s (release to power off).
void device_release_to_stop_handler(void (*cb)(void));
#endif
