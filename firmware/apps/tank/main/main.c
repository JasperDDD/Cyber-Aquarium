#include "device.h"
#include "graphics.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "freertos/semphr.h"
#include <string.h>
#include "display_check.h"
#include <stdatomic.h>
#if defined(AQUARIUM_D395_TEST) || defined(AQUARIUM_LOCAL_OTA)
#define TANK_PANEL
#include "driver/ledc.h"
#endif
#if defined(AQUARIUM_D395_TEST) && !defined(AQUARIUM_LOCAL_OTA)
#define TANK_COLOR_TEST
#include "pattern.h"
#endif

static const char *TAG = "tank";
static QueueHandle_t snapshots;
static SemaphoreHandle_t frame_done;
#ifndef AQUARIUM_LOCAL_OTA
static TaskHandle_t sound_task;
#endif
static esp_lcd_panel_handle_t panel;
#ifndef AQUARIUM_LOCAL_OTA
static uint16_t *frames[2];
#endif
#ifdef AQUARIUM_LOCAL_OTA
#include "reef_scan.h"
#include "duo/bgm_qoa.h"
#include "tank_assets.h"
#include "esp_cpu.h"
#include "esp_random.h"
static uint8_t *scratch;
// Ordinary .bss on the S3 is internal. Never allocate these lists from PSRAM.
static ReefScan scan_list[2];
static atomic_uint target_duty = LIGHT_DEFAULT, target_theme = 3, lens_override, longest_fill, slow_blocks;
static atomic_bool bold_lines = false, fixed_view, redraw, feed_pending, tap_pending;
static atomic_bool thoughts_enabled = true;
static atomic_bool reef_loaded;
static atomic_bool boot_anim_pending, wake_resume_pending;
static atomic_bool shutdown_anim_active, shutdown_anim_req, shutdown_anim_finished;
static atomic_bool wake_fade_active, poweroff_hold_cue;
static atomic_uint wake_fade_step, shutdown_dim_pct = 100;
static atomic_uint audio_cue_pending; // 0=none, 1=muted, 2=unmuted/skip
static int selected_lens(void) {
    unsigned value = lens_override;
    return value ? (int)value : device_lens();
}
static ReefPlayer reef;
static BgmPlayer bgm;
#elif defined(TANK_PANEL)
static TankProjection projection;
#else
static uint16_t *scene;
#endif
enum { LCD_WIDTH = 480, LCD_HEIGHT = 480, LCD_R4_GPIO = 21, LCD_R5_GPIO = 40 };

#ifdef TANK_PANEL
// Only the timer task changes the LEDC output. A stalled render task cannot
// extend the window. The counter reports completed RGB buffers on the S3.
static atomic_uint phase = D395_OFF, rendered, vsyncs;
#ifdef AQUARIUM_LOCAL_OTA
// Publish one complete picture. Only the first block can change sources.
enum { FLIP_IDLE, FLIP_SUBMITTED, FLIP_LATCHED };
static atomic_uint flip, light_duty;
static atomic_bool drawing, reading_pixels;
static atomic_uint scan_starts, scan_gaps;

static unsigned submitted_index;
#endif
static bool IRAM_ATTR vsync(esp_lcd_panel_handle_t lcd, const esp_lcd_rgb_panel_event_data_t *ev,
                            void *ctx) {
    atomic_store_explicit(&vsyncs, atomic_load_explicit(&vsyncs, memory_order_relaxed) + 1,
                          memory_order_relaxed);
#ifdef AQUARIUM_LOCAL_OTA
    static unsigned previous;
    unsigned starts = scan_starts;
    if (previous && starts == previous) scan_gaps = scan_gaps + 1;
    previous = starts;
    if (flip == FLIP_LATCHED) {
        flip = FLIP_IDLE;
        BaseType_t wake = pdFALSE;
        xSemaphoreGiveFromISR(frame_done, &wake);
        return wake == pdTRUE;
    }
#endif
    return false;
}
static atomic_bool disabled;
#ifdef AQUARIUM_LOCAL_OTA
// tone_active interlocks screen-off previews only. i2s_busy owns all audio,
// including automatic warnings that may play over a dimmed, running scene.
static atomic_bool light_wanted, scan_ok, i2s_busy, tone_active, audio_error;
static atomic_bool bgm_wanted, bgm_playing, bgm_skip_pending, splash_mix_pending;
static atomic_uint tones_sent, warnings_sent, bgm_track_num;
static atomic_uint animation_frames, animation_skips, animation_tick;
static atomic_uint speaker_volume = TONE_STANDARD, unmuted_volume = TONE_STANDARD;
#endif
static void disable_test(esp_err_t err) {
    disabled = true;
#ifdef AQUARIUM_LOCAL_OTA
    light_wanted = false;
    light_duty = 0;
#endif
    atomic_store(&phase, D395_OFF);
    // Fall back to a digital low even if the LEDC driver is unavailable.
    gpio_set_level(GPIO_NUM_41, 0);
    gpio_set_direction(GPIO_NUM_41, GPIO_MODE_OUTPUT);
    ESP_LOGE(TAG, "D395 test disabled, BL=OFF: %s", esp_err_to_name(err));
}

static void display_tick(void *arg) {
    if (disabled) return;
    static uint32_t started, last_sync, last_sync_count;
    const uint32_t now = millis(), count = atomic_load(&rendered);
    const unsigned syncs = atomic_load(&vsyncs);
#ifdef AQUARIUM_LOCAL_OTA
    static unsigned last_starts;
    const unsigned starts = scan_starts;
    if (syncs != last_sync_count && starts != last_starts) {
        last_starts = starts;
#else
    if (syncs != last_sync_count) {
#endif
        last_sync_count = syncs;
        last_sync = now;
    }
    unsigned current = atomic_load(&phase);
    const bool valid = count && syncs && now - last_sync < 250 &&
                       !device_stopping() && !device_maintenance() &&
#ifdef AQUARIUM_LOCAL_OTA
                       reef_loaded;
#else
                       true;
#endif
#ifdef AQUARIUM_LOCAL_OTA
    static LightSequence sequence;
    static ButtonClicks button_clicks;
    scan_ok = valid;
    const bool raw_click = device_take_display_click();
    if (!valid || !device_is_ready() || tone_active || shutdown_anim_active || poweroff_hold_cue) {
        button_clicks = (ButtonClicks){0};
    } else if (!light_wanted) {
        button_clicks = (ButtonClicks){0};
        if (raw_click) {
            /* Short-press SW1 while asleep -> immediate smooth fade-in wake (0 ms wait!) */
            shutdown_anim_active = false;
            shutdown_anim_req = false;
            shutdown_dim_pct = 100;
            poweroff_hold_cue = false;
            wake_resume_pending = true;
            wake_fade_step = 0;
            wake_fade_active = true;
            light_wanted = true;
        }
    } else {
        /* Awake SW1 multi-click gestures:
         *   1-click: instant sleep screen-off
         *   2-click: toggle mute / restore volume (persisted)
         *   3-click: next BGM track (or start random BGM if currently stopped)
         *   4-click: wake local Wi-Fi AP hotspot for 3 minutes */
        unsigned clicks = collect_clicks(&button_clicks, now, raw_click, device_key_held());
        if (clicks == 1) {
            bgm_wanted = false;
            wake_fade_active = false;
            light_wanted = false;
        } else if (clicks == 2) {
            unsigned cur = atomic_load(&speaker_volume);
            if (cur > 0) {
                unmuted_volume = cur;
                speaker_volume = 0;
                device_save_settings_debounced(SPEAKER_VOLUME, 0);
                audio_cue_pending = 1;
            } else {
                unsigned restore = atomic_load(&unmuted_volume);
                if (!restore || restore > TONE_MAX) restore = TONE_STANDARD;
                speaker_volume = restore;
                device_save_settings_debounced(SPEAKER_VOLUME, restore);
                audio_cue_pending = 2;
            }
        } else if (clicks == 3) {
            if (bgm.tracks && !audio_error && !device_battery_low()) {
                unsigned cur = atomic_load(&speaker_volume);
                if (cur == 0) {
                    unsigned restore = atomic_load(&unmuted_volume);
                    if (!restore || restore > TONE_MAX) restore = TONE_STANDARD;
                    speaker_volume = restore;
                    device_save_settings_debounced(SPEAKER_VOLUME, restore);
                }
                if (!bgm_wanted || !bgm_playing) bgm_wanted = true;
                else bgm_skip_pending = true;
                audio_cue_pending = 2;
            }
        } else if (clicks >= 4) {
            local_wake_ap();
            audio_cue_pending = 2;
        }
    }
    const bool wanted = light_wanted;
    bool fixed = fixed_view;
    unsigned desired = target_duty;
    if (shutdown_anim_active) {
        unsigned pct = shutdown_dim_pct;
        desired = (desired * pct) / 100u;
        if (desired < LIGHT_MIN) desired = LIGHT_MIN;
    } else if (wake_fade_active) {
        unsigned step = wake_fade_step;
        desired = light_wake_fade_target(desired, step);
        if (sequence.duty > 0) {
            if (step + 1u >= WAKE_FADE_STEPS) wake_fade_active = false;
            else wake_fade_step = step + 1u;
        }
    }
    unsigned target = device_battery_low() && desired > LIGHT_LOW_BATTERY_MAX
                          ? LIGHT_LOW_BATTERY_MAX : desired;
    light_control(&sequence, now, count, valid && wanted && !tone_active, fixed, target);
    if (wanted && !sequence.requested) {
        shutdown_anim_active = false;
        wake_fade_active = false;
        light_wanted = false;
    }
    const unsigned duty = sequence.duty;
    const unsigned next = !duty ? D395_OFF : fixed ? D395_STILL : D395_SCENE;
    if (light_duty == duty && current == next) return;
    const bool change_pwm = light_duty != duty;
#else
    static uint32_t last_frame, last_count;
    if (count != last_count) {
        last_count = count;
        last_frame = now;
    }
    const bool fresh = valid && (current == D395_STILL || now - last_frame < 500);
    const bool click = device_take_display_click();
    const bool enable = fresh && click;
    const unsigned next = current == D395_OFF ? (enable ? D395_BARS : D395_OFF) :
                          (!fresh || click ? D395_OFF : d395_phase(now - started));
    const unsigned duty = next == D395_OFF ? 0 : 256;
    if (current == next) return;
    const bool change_pwm = current == D395_OFF || next == D395_OFF;
#endif
    if (change_pwm && duty >= 1024) {
        if (current == D395_OFF) started = now;
        // True 100% solid HIGH on CTRL: TPS61165 full-scale 200 mV DC (20.0 mA, zero ripple).
        esp_err_t err = ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 1);
        if (err != ESP_OK) {
            disable_test(err);
            return;
        }
    } else if (change_pwm && duty) {
        if (current == D395_OFF) started = now;
        // TPS61165: 200 mV / 10 ohm times PWM duty, both strings combined.
        // One writer only. The combined thread-safe API requires a fade service.
        esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
        if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
        if (err != ESP_OK) {
            disable_test(err);
            return;
        }
    } else if (change_pwm) {
        esp_err_t err = ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        if (err != ESP_OK) {
            disable_test(err);
            return;
        }
    }
#ifdef AQUARIUM_LOCAL_OTA
    light_duty = duty;
    if (current == next) return;
#else
    if (current == D395_STILL) last_frame = now;
#endif
    atomic_store(&phase, next);
    static const char *names[] = {"bars", "still", "tank", "off"};
    ESP_LOGI(TAG, "D395 %s frames=%u vsyncs=%u elapsed_ms=%u", names[next], (unsigned)count,
             syncs, (unsigned)(now - started));
}

static void display_init(void) {
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 20000, .clk_cfg = LEDC_USE_APB_CLK,
    };
    const ledc_channel_config_t led = {
        .gpio_num = GPIO_NUM_41, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0, .timer_sel = LEDC_TIMER_0, .duty = 0,
    };
    esp_err_t err = ledc_timer_config(&timer);
    if (err == ESP_OK) err = ledc_channel_config(&led);
    const esp_timer_create_args_t args = {.callback = display_tick, .name = "d395"};
    esp_timer_handle_t tick;
    if (err == ESP_OK) err = esp_timer_create(&args, &tick);
    if (err == ESP_OK) err = esp_timer_start_periodic(tick, 50000);
    if (err != ESP_OK) {
        disable_test(err);
        return;
    }
    ESP_LOGI(TAG, "D395 PWM ready, BL=OFF");
}
#endif

#ifdef TANK_COLOR_TEST
static void draw_pattern(uint16_t *pixels) {
    for (unsigned y = 0; y < LCD_HEIGHT; ++y)
        for (unsigned x = 0; x < LCD_WIDTH; ++x)
            pixels[y * LCD_WIDTH + x] = bench_pixel(x, y, LCD_WIDTH, 0);
}
#endif

#ifdef AQUARIUM_LOCAL_OTA
static bool IRAM_ATTR fill_lines(esp_lcd_panel_handle_t lcd, void *buffer, int pos_px,
                                 int bytes, void *ctx) {
    const uint32_t since = esp_cpu_get_cycle_count();
    static unsigned front;
    static bool read_frame;
    if (pos_px == 0) {
        scan_starts = scan_starts + 1;
        const bool swap = flip == FLIP_SUBMITTED;
        if (swap) {
            front = submitted_index;
            flip = FLIP_LATCHED;
        }
        // One source for the entire scan, including turn-on and turn-off.
        read_frame = swap || light_wanted;
        reading_pixels = read_frame;
    }
    reef_lines(buffer, read_frame ? &scan_list[front] : NULL, pos_px / LCD_WIDTH,
               bytes / (LCD_WIDTH * sizeof(uint16_t)));
    uint32_t cycles = esp_cpu_get_cycle_count() - since;
    if (cycles > longest_fill) longest_fill = cycles;
    // 20 lines take ~753 us at 13.33 MHz, 502 clocks per line.
    if (cycles >= 650 * CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ) slow_blocks = slow_blocks + 1;
    return false;
}
#else
static bool IRAM_ATTR complete(esp_lcd_panel_handle_t lcd, const esp_lcd_rgb_panel_event_data_t *ev,
                               void *ctx) {
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(frame_done, &wake);
    return wake == pdTRUE;
}
#endif

static esp_err_t init_lcd(void) {
    const esp_lcd_rgb_panel_config_t rgb = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .timings =
            {
                // Use the panel datasheet's typical timing and the vendor ESP32-S3 clock phase.
#ifdef TANK_PANEL
                .pclk_hz = 13333333, // 160 MHz / 12, within the panel's 13-17 MHz range
#else
                .pclk_hz = 15000000,
#endif
                .h_res = LCD_WIDTH,
                .v_res = LCD_HEIGHT,
                .hsync_pulse_width = 2,
                .hsync_back_porch = 18,
                .hsync_front_porch = 2,
                .vsync_pulse_width = 2,
                .vsync_back_porch = 18,
                .vsync_front_porch = 2,
                .flags =
                    {
                        .hsync_idle_low = false,
                        .vsync_idle_low = false,
                        .de_idle_high = false,
                        .pclk_active_neg = false,
                    },
            },
        .data_width = 16,
        .bits_per_pixel = 16,
#ifdef AQUARIUM_LOCAL_OTA
        .flags.no_fb = true, // app owns both pictures, DMA reads internal RAM only
#else
        .num_fbs = 2,
        .flags.fb_in_psram = true,
#endif
        .bounce_buffer_size_px = 20 * LCD_WIDTH,
        .dma_burst_size = 64,
        .hsync_gpio_num = 38,
        .vsync_gpio_num = 39,
        .de_gpio_num = 48,
        .pclk_gpio_num = 47,
        .disp_gpio_num = -1,
        .data_gpio_nums = {4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, LCD_R4_GPIO, LCD_R5_GPIO},
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&rgb, &panel), TAG, "RGB allocation");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "reset");
    const esp_lcd_rgb_panel_event_callbacks_t cb = {
#ifdef AQUARIUM_LOCAL_OTA
        .on_bounce_empty = fill_lines,
#else
        .on_frame_buf_complete = complete,
#endif
#ifdef TANK_PANEL
        .on_vsync = vsync,
#endif
    };
    ESP_RETURN_ON_ERROR(esp_lcd_rgb_panel_register_event_callbacks(panel, &cb, NULL), TAG,
                        "frame events");
#ifdef AQUARIUM_LOCAL_OTA
    scratch = heap_caps_aligned_calloc(64, LCD_WIDTH * LCD_HEIGHT, sizeof(uint8_t),
                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scratch) return ESP_ERR_NO_MEM;
#else
    ESP_RETURN_ON_ERROR(
        esp_lcd_rgb_panel_get_frame_buffer(panel, 2, (void **)&frames[0], (void **)&frames[1]), TAG,
        "buffers");
#endif
    return esp_lcd_panel_init(panel);
}

static void render(void *unused) {
#ifdef AQUARIUM_LOCAL_OTA
    uint32_t tick, previous = REEF_HOLD;
#else
    static World world;
#endif
    int index = 1;
#ifndef AQUARIUM_LOCAL_OTA
    int prev[2] = {0};
#endif
#ifdef AQUARIUM_LOCAL_OTA
    // Allocate the LCD and GDMA interrupts here on core 1. Bounce-buffer
    // refills can preempt painting instead of racing it for PSRAM on core 0.
    esp_err_t err = init_lcd();
    if (err != ESP_OK) {
        disable_test(err);
        vTaskDelete(NULL);
        return;
    }
#endif
#ifdef TANK_COLOR_TEST
    unsigned previous_mode = D395_OFF;
#endif
    for (;;) {
#ifdef AQUARIUM_LOCAL_OTA
        xQueueReceive(snapshots, &tick, portMAX_DELAY);
        drawing = true;
        // Draw one boot frame for the self-test, then sleep between requests.
        if (device_maintenance() || device_stopping() || !reef_loaded ||
            (rendered && (!light_wanted || (phase == D395_STILL && !redraw)))) {
            drawing = false;
            continue;
        }
        atomic_exchange(&redraw, false);
        int lens = selected_lens();
#else
        xQueueReceive(snapshots, &world, portMAX_DELAY);
        int lens = device_lens();
#endif
#ifdef TANK_COLOR_TEST
        const unsigned mode = atomic_load(&phase);
        if (mode == D395_STILL && previous_mode == D395_STILL) continue;
        previous_mode = mode;
        if (mode == D395_BARS) {
            draw_pattern(frames[index]);
            prev[index] = 0;  // clear the entire test image when returning to the tank
        } else
#endif
        {
#ifndef AQUARIUM_LOCAL_OTA
            if (prev[index] != lens)
                memset(frames[index], 0, 480 * 480 * 2);
            prev[index] = lens;
#endif
#ifdef AQUARIUM_LOCAL_OTA
            // Warm up both scan buffers on the current pose, with no address overlay.
            // A non-NULL empty caption holds the cursor without advancing it.
            bool fixed = fixed_view;
            if (phase != D395_SCENE || fixed) tick = REEF_HOLD;
            unsigned theme = target_theme;
            if (reef.theme != theme) reef_set_theme(&reef, theme);
            bool th_on = thoughts_enabled;
            if (reef.hide_thoughts == th_on) reef_set_thoughts(&reef, th_on);
            if (atomic_exchange(&wake_resume_pending, false))
                reef_wake_resume(&reef);
            if (atomic_exchange(&boot_anim_pending, false))
                reef_start_boot_anim(&reef);
            if (atomic_exchange(&shutdown_anim_req, false))
                reef_start_shutdown_anim(&reef);
            bool hold_cue = poweroff_hold_cue;
            if (reef_trans_mode(&reef) == REEF_TRANS_NONE && reef.hold_cue != hold_cue)
                reef_set_hold_cue(&reef, hold_cue);
            reef_set_bgm_playing(&reef, bgm_playing && atomic_load(&speaker_volume) > 0);
            if (tick != REEF_HOLD) {
                unsigned ac = atomic_exchange(&audio_cue_pending, 0);
                if (ac) reef_notify_audio_cue(&reef, ac == 2);
            }
            if (tick != REEF_HOLD && atomic_exchange(&feed_pending, false))
                reef_trigger_feed(&reef);
            if (tick != REEF_HOLD && atomic_exchange(&tap_pending, false))
                reef_trigger_tap(&reef, 150, 120);
            char address[26] = {0};
            if (fixed && light_wanted) local_display_address(address, sizeof(address));
            if (!reef_draw_idx(&reef, scratch, lens, tick, tick == REEF_HOLD ? address : NULL) ||
                !reef_pack_idx(&scan_list[index], &reef, scratch, bold_lines)) {
                drawing = false;
                disable_test(ESP_ERR_INVALID_RESPONSE);
                vTaskDelete(NULL);
                return;
            }
            if (reef_trans_mode(&reef) == REEF_TRANS_SHUTDOWN) {
                unsigned sf = reef_trans_frame(&reef);
                /* Keep 100% DC brightness through full R->L giant wave sweep (0..37),
                 * then smoothly fade dissolving seafoam sparkles to black (38..51 = 583 ms). */
                if (sf >= 38u) {
                    unsigned rem = sf >= REEF_SHUTDOWN_FRAMES - 1u ? 0u : (REEF_SHUTDOWN_FRAMES - 1u - sf);
                    unsigned pct = (rem * 100u) / (REEF_SHUTDOWN_FRAMES - 1u - 38u);
                    shutdown_dim_pct = pct < 5u ? 5u : pct;
                }
                if (reef_shutdown_done(&reef)) {
                    shutdown_anim_active = false;
                    light_wanted = false;
                    shutdown_anim_finished = true;
                }
            }
#elif defined(TANK_PANEL)
            render_projected_tank(&world, frames[index], lens, &projection);
#else
            render_tank(&world, scene);
            project_tank(scene, frames[index], lens);
#endif
        }
#ifdef AQUARIUM_LOCAL_OTA
        submitted_index = index;
        flip = FLIP_SUBMITTED;
        drawing = false;
#else
        ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel, 0, 0, 480, 480, frames[index]));
        xSemaphoreTake(frame_done, 0);
#endif
        xSemaphoreTake(frame_done, portMAX_DELAY);
#ifdef AQUARIUM_LOCAL_OTA
        // 只统计经过换帧确认的动画，排除预热和地址静帧。
        if (tick != REEF_HOLD) {
            if (previous != REEF_HOLD) {
                unsigned delta = (tick + reef.cycle - previous) % reef.cycle;
                if (delta > 1) animation_skips += delta - 1;
            }
            previous = tick;
            animation_tick = tick;
            ++animation_frames;
        } else {
            previous = REEF_HOLD;
        }
#endif
#ifdef TANK_PANEL
        atomic_fetch_add(&rendered, 1);
#endif
        index ^= 1;
    }
}

static i2s_chan_handle_t tx;
static esp_err_t init_audio(void) {
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    chan.dma_desc_num = 4;
    chan.dma_frame_num = 160;
    chan.auto_clear = true;
    const i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = 42, .ws = 2, .dout = 18, .din = I2S_GPIO_UNUSED},
    };

    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan, &tx, NULL), TAG, "I2S");
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(tx, &cfg), TAG, "audio");
#ifdef AQUARIUM_LOCAL_OTA
    return ESP_OK; // leave BCLK and WS stopped until actual playback
#else
    return i2s_channel_enable(tx);
#endif
}

// Same waveform for both cue IDs, separate completion counters.
enum { WARNING_AUTO = TONE_BOOST + 1, WARNING_PREVIEW };
// Zero selects the existing splash. Sample the volume once per playback.
static esp_err_t play_audio(unsigned tone_level) {
    const bool warning = tone_level == WARNING_AUTO || tone_level == WARNING_PREVIEW;
#ifdef AQUARIUM_LOCAL_OTA
    unsigned level = tone_level && !warning ? tone_level : atomic_load(&speaker_volume);
#else
    unsigned level = tone_level ? tone_level : TONE_STANDARD;
#endif
    esp_err_t err = ESP_OK;
    int16_t data[320];
    const unsigned length = warning ? ALERT_SAMPLES + TONE_DRAIN :
                            tone_level ? TONE_SAMPLES + TONE_DRAIN : 2880;
    for (unsigned n = 0; n < length; n += 160) {
        if (device_maintenance() || device_stopping()) {
            err = ESP_ERR_INVALID_STATE;
            break;
        }
        for (unsigned j = 0; j < 160; j++)
            data[2 * j] = data[2 * j + 1] = tone_level ? tone_sample(n + j, level, warning)
                                                       : volume_sample(splash_pcm(n + j), level);
        size_t count = 0;
        err = i2s_channel_write(tx, data, sizeof(data), &count, 80);
        if (err != ESP_OK || count != sizeof(data)) {
            if (err == ESP_OK) err = ESP_ERR_TIMEOUT;
            break;
        }
    }
    return err;
}

#ifndef AQUARIUM_LOCAL_OTA
static void sound(void *unused) {
    for (;;) {
        ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
        play_audio(0);
    }
}
#else
// U5 SD is pulled up by R21. Keep the clock pins and data low when idle.
static void audio_idle(void) {
    const gpio_num_t pins[] = {GPIO_NUM_42, GPIO_NUM_2, GPIO_NUM_18};
    for (unsigned i = 0; i < sizeof(pins) / sizeof(pins[0]); ++i) {
        gpio_set_level(pins[i], 0);
        gpio_set_direction(pins[i], GPIO_MODE_OUTPUT);
    }
}

// Allocate the audio task and DMA channel only while playing. Neither is
// needed to boot, confirm an OTA image, or run the screen.
static void sound_once(void *arg) {
    const unsigned tone_level = (unsigned)(uintptr_t)arg;
    esp_err_t err = init_audio();
    if (err == ESP_OK && !device_maintenance() && !device_stopping()) {
        err = i2s_channel_enable(tx);
        if (err == ESP_OK) {
            err = play_audio(tone_level);
            esp_err_t stopped = i2s_channel_disable(tx);
            if (stopped != ESP_OK) err = stopped;
        }
    } else if (err == ESP_OK) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (tx) {
        esp_err_t deleted = i2s_del_channel(tx);
        if (deleted != ESP_OK) err = deleted;
        tx = NULL;
    }
    audio_idle();
    if (err == ESP_OK && tone_level == WARNING_AUTO) ++warnings_sent;
    else if (err == ESP_OK && tone_level) ++tones_sent;
    if (err != ESP_OK && !device_stopping() && !device_maintenance()) audio_error = true;
    ESP_LOGI(TAG, "I2S output %s", esp_err_to_name(err));
    tone_active = false;
    i2s_busy = false;
    vTaskDelete(NULL);
}

static void bgm_loop(void *arg) {
    (void)arg;
    esp_err_t err = init_audio();
    if (err == ESP_OK && !device_maintenance() && !device_stopping()) {
        err = i2s_channel_enable(tx);
        if (err == ESP_OK) {
            bgm_start_random(&bgm);
            bgm_track_num = bgm_current_number(&bgm);
            bgm_playing = true;
            ESP_LOGI(TAG, "BGM start random track=%u/%u", (unsigned)bgm_track_num, bgm.tracks);
            int16_t mono[160], stereo[320];
            unsigned splash_pos = 2880;
            bool stopping_bgm = false;
            for (;;) {
                const bool must_stop = !bgm_wanted || !light_wanted || phase == D395_OFF ||
                                       device_maintenance() || device_stopping() ||
                                       device_battery_low() || atomic_load(&speaker_volume) == 0;
                if (must_stop && !stopping_bgm) {
                    bgm_request_stop(&bgm);
                    stopping_bgm = true;
                }
                if (!stopping_bgm && atomic_exchange(&bgm_skip_pending, false))
                    bgm_request_next(&bgm);
                if (!stopping_bgm && atomic_exchange(&splash_mix_pending, false))
                    splash_pos = 0;
                unsigned vol = atomic_load(&speaker_volume);
                bool done = bgm_render(&bgm, mono, 160, volume_peak(vol), splash_pos < 2880);
                bgm_track_num = bgm_current_number(&bgm);
                for (unsigned j = 0; j < 160; j++) {
                    int32_t s = mono[j];
                    if (splash_pos < 2880) {
                        s += volume_sample(splash_pcm(splash_pos++), vol);
                        if (s > 16384) s = 16384;
                        else if (s < -16384) s = -16384;
                    }
                    stereo[2 * j] = stereo[2 * j + 1] = (int16_t)s;
                }
                size_t count = 0;
                err = i2s_channel_write(tx, stereo, sizeof(stereo), &count, 80);
                if (err != ESP_OK || count != sizeof(stereo)) {
                    if (err == ESP_OK) err = ESP_ERR_TIMEOUT;
                    break;
                }
                if (done) {
                    // Drain 40 ms of silence so MAX98357A shuts down click-free.
                    memset(stereo, 0, sizeof(stereo));
                    for (unsigned d = 0; d < 4; d++) {
                        size_t z = 0;
                        i2s_channel_write(tx, stereo, sizeof(stereo), &z, 80);
                    }
                    break;
                }
            }
            esp_err_t stopped = i2s_channel_disable(tx);
            if (stopped != ESP_OK && err == ESP_OK) err = stopped;
        }
    } else if (err == ESP_OK) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (tx) {
        esp_err_t deleted = i2s_del_channel(tx);
        if (deleted != ESP_OK && err == ESP_OK) err = deleted;
        tx = NULL;
    }
    audio_idle();
    if (err != ESP_OK && !device_stopping() && !device_maintenance()) audio_error = true;
    ESP_LOGI(TAG, "BGM stopped (%s)", esp_err_to_name(err));
    bgm_playing = false;
    bgm_track_num = 0;
    i2s_busy = false;
    vTaskDelete(NULL);
}

static bool start_bgm(void) {
    if (!bgm.tracks || audio_error || !bgm_wanted || !light_wanted || phase == D395_OFF ||
        device_battery_low() || !atomic_load(&speaker_volume) ||
        device_maintenance() || device_stopping())
        return false;
    if (atomic_exchange(&i2s_busy, true)) return false;
    if (!bgm_wanted || !light_wanted || phase == D395_OFF || device_battery_low() ||
        device_maintenance() || device_stopping() || tone_active) {
        i2s_busy = false;
        return false;
    }
    if (xTaskCreatePinnedToCore(bgm_loop, "bgm", 6144, NULL, 4, NULL, 0) != pdPASS) {
        audio_error = true;
        i2s_busy = false;
        return false;
    }
    return true;
}

static esp_err_t start_audio(unsigned tone_level) {
    if (!speaker_volume || tone_level > WARNING_PREVIEW) return ESP_ERR_INVALID_STATE;
    if (audio_error) return ESP_FAIL;
    if (tone_level == 0 && bgm_playing) {
        splash_mix_pending = true;
        return ESP_OK;
    }
    const bool automatic = tone_level == WARNING_AUTO;
    if (atomic_exchange(&i2s_busy, true)) return ESP_ERR_INVALID_STATE;
    // Only automatic low-battery cues may coexist with the panel, and only
    // after the existing low-power PWM ramp has finished. Never interrupt BGM.
    if (!panel_allows_cue(automatic, light_duty, shutdown_anim_active || poweroff_hold_cue,
                          light_wanted, phase == D395_OFF) ||
        device_maintenance() || device_stopping() || bgm_playing) {
        i2s_busy = false;
        return ESP_ERR_INVALID_STATE;
    }
    tone_active = !automatic;
    if (xTaskCreatePinnedToCore(sound_once, "audio", 6144, (void *)(uintptr_t)tone_level, 4, NULL, 0) != pdPASS) {
        audio_error = true;
        tone_active = false;
        i2s_busy = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static bool start_battery_warning(void) {
    return start_audio(WARNING_AUTO) == ESP_OK;
}

static OutputStatus output_status(void) {
    const bool on = phase != D395_OFF;
    return (OutputStatus){
        .fps = REEF_FPS, .animation_frames = animation_frames,
        .animation_tick = animation_tick, .animation_skips = animation_skips,
        .frames = rendered, .syncs = vsyncs, .light_on = on, .scanning = scan_ok && !disabled,
        .duty = light_duty, .drawing = drawing || flip != FLIP_IDLE, .reading = reading_pixels,
        .starts = scan_starts, .gaps = scan_gaps, .still = phase == D395_STILL,
        .target = target_duty, .theme = target_theme, .bold = bold_lines, .fixed = fixed_view,
        .thoughts = thoughts_enabled, .lens_mm = selected_lens(), .slow_blocks = slow_blocks,
        .max_fill_us = longest_fill / CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .light_ms = 0, // no automatic display timeout
        .panel_error = disabled, .audio_active = i2s_busy, .audio_error = audio_error,
        .tones = tones_sent, .volume = speaker_volume, .warnings = warnings_sent,
        .bgm_wanted = bgm_wanted, .bgm_playing = bgm_playing,
        .bgm_track = bgm_track_num, .bgm_tracks = bgm.tracks,
        .reef_ready = reef_loaded,
    };
}

static void prepare_asset(uint8_t role) {
    if (role == ASSET_ROLE_REEF) {
        light_wanted = false;
        reef_loaded = false;
        memset(&reef, 0, sizeof(reef));
        tank_asset_unmap(ASSET_ROLE_REEF);
    } else if (role == ASSET_ROLE_BGM) {
        bgm_wanted = false;
        memset(&bgm, 0, sizeof(bgm));
        tank_asset_unmap(ASSET_ROLE_BGM);
    }
}

// Called with outputs quiesced. Use the actual parsers before committing
// the index, then drop all pointers into the temporary flash region.
static bool validate_asset(uint8_t role, const uint8_t *data, size_t size) {
    bool ok = role == ASSET_ROLE_REEF ? reef_init(&reef, data, size)
                                     : bgm_init(&bgm, data, size);
    prepare_asset(role);
    return ok;
}

static bool reload_asset(uint8_t role) {
    if (role == ASSET_ROLE_REEF) {
        const uint8_t *ptr = NULL;
        size_t sz = 0;
        TankAssetInfo ai = {0};
        bool ok = tank_asset_mount(ASSET_ROLE_REEF, &ptr, &sz, &ai) &&
                  reef_init(&reef, ptr, sz);
        tank_asset_set_parsed(ASSET_ROLE_REEF, ok);
        if (ok) {
            reef_pet_seed(&reef, esp_random());
            reef_loaded = true;
            redraw = true;
            ESP_LOGI(TAG, "reef asset mounted v%s (%u B, frames=%u)",
                     ai.version, (unsigned)sz, reef.frames);
        } else {
            memset(&reef, 0, sizeof(reef));
            reef_loaded = false;
            ESP_LOGW(TAG, "reef asset unavailable (recovery mode active)");
        }
        return ok;
    }
    if (role == ASSET_ROLE_BGM) {
        const uint8_t *ptr = NULL;
        size_t sz = 0;
        TankAssetInfo ai = {0};
        bool ok = tank_asset_mount(ASSET_ROLE_BGM, &ptr, &sz, &ai) &&
                  bgm_init(&bgm, ptr, sz);
        tank_asset_set_parsed(ASSET_ROLE_BGM, ok);
        if (ok) {
            bgm_seed(&bgm, esp_random());
            ESP_LOGI(TAG, "bgm asset mounted v%s (%u B, tracks=%u)",
                     ai.version, (unsigned)sz, bgm.tracks);
        } else {
            memset(&bgm, 0, sizeof(bgm));
            ESP_LOGW(TAG, "bgm asset unavailable");
        }
        return ok;
    }
    return false;
}

static void request_shutdown_outro(void) {
    wake_fade_active = false;
    if (!reef_loaded || !light_wanted || phase == D395_OFF || fixed_view || disabled || device_maintenance()) {
        shutdown_anim_active = false;
        light_wanted = false;
        shutdown_anim_finished = true;
        return;
    }
    bgm_wanted = false;
    shutdown_anim_finished = false;
    shutdown_dim_pct = 100;
    shutdown_anim_active = true;
    shutdown_anim_req = true;
}

static void on_hold_poweroff_cue(void) {
    if (!reef_loaded || disabled || device_maintenance() || tone_active) return;
    wake_fade_active = false;
    poweroff_hold_cue = true;
    if (!light_wanted || phase == D395_OFF) {
        /* Wake briefly from sleep so the surging right-edge wave confirms power-off armed! */
        fixed_view = false;
        wake_resume_pending = true;
        light_wanted = true;
    }
}

static void run_poweroff_animation(void) {
    wake_fade_active = false;
    if (!reef_loaded || disabled || device_maintenance()) {
        poweroff_hold_cue = false;
        light_wanted = false;
        return;
    }
    if (!light_wanted || phase == D395_OFF) {
        fixed_view = false;
        wake_resume_pending = true;
        light_wanted = true;
        for (unsigned n = 0; n < 30 && phase != D395_SCENE; ++n)
            vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (fixed_view || phase != D395_SCENE) {
        poweroff_hold_cue = false;
        light_wanted = false;
        return;
    }
    ESP_LOGI(TAG, "playing giant wave R->L shutdown animation before power off");
    request_shutdown_outro();
    poweroff_hold_cue = false;
    for (unsigned n = 0; n < 160; ++n) {
        if (shutdown_anim_finished && phase == D395_OFF && !bgm_playing) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    shutdown_anim_active = false;
    light_wanted = false;
    for (unsigned n = 0; n < 15 && phase != D395_OFF; ++n)
        vTaskDelay(pdMS_TO_TICKS(10));
}

// Called from the local HTTP server task. Do not persist test commands.
static esp_err_t output_control(OutputCommand cmd, unsigned value) {
    if (cmd == SPEAKER_VOLUME) {
        if (value > TONE_MAX) return ESP_ERR_INVALID_ARG;
        if (tone_active) return ESP_ERR_INVALID_STATE;
        if (value > 0) unmuted_volume = value;
        speaker_volume = value;
        device_save_settings_debounced(SPEAKER_VOLUME, value);
        return ESP_OK;
    }
    if (cmd == AP_WAKE) {
        local_wake_ap();
        for (unsigned n = 0; n < 30 && !local_ap_active(); ++n)
            vTaskDelay(pdMS_TO_TICKS(10));
        return ESP_OK;
    }
    if (cmd == AP_AUTO_ON || cmd == AP_AUTO_OFF) {
        device_save_settings_debounced(cmd, 0);
        if (cmd == AP_AUTO_OFF) {
            local_wake_ap();
            for (unsigned n = 0; n < 30 && !local_ap_active(); ++n)
                vTaskDelay(pdMS_TO_TICKS(10));
        }
        return ESP_OK;
    }
    if (cmd == BGM_ON || cmd == BGM_OFF || cmd == BGM_NEXT) {
        if (!bgm.tracks || audio_error || tone_active) return ESP_ERR_INVALID_STATE;
        if (cmd == BGM_ON) {
            if (!atomic_load(&speaker_volume)) return ESP_ERR_INVALID_STATE;
            bgm_wanted = true;
            if (light_wanted && phase != D395_OFF && !device_battery_low()) {
                start_bgm();
                for (unsigned n = 0; n < 25 && !bgm_playing; ++n)
                    vTaskDelay(pdMS_TO_TICKS(10));
            }
            return ESP_OK;
        }
        if (cmd == BGM_OFF) {
            bgm_wanted = false;
            for (unsigned n = 0; n < 30 && bgm_playing; ++n)
                vTaskDelay(pdMS_TO_TICKS(10));
            return ESP_OK;
        }
        if (!bgm_wanted || !bgm_playing) return ESP_ERR_INVALID_STATE;
        unsigned before = bgm_track_num;
        bgm_skip_pending = true;
        for (unsigned n = 0; n < 20 && bgm_track_num == before && bgm_playing; ++n)
            vTaskDelay(pdMS_TO_TICKS(10));
        return ESP_OK;
    }
    if (cmd == SPEAKER_TONE || cmd == SPEAKER_SOFT || cmd == SPEAKER_HIGH ||
        cmd == SPEAKER_BOOST || cmd == SPEAKER_BATTERY_PREVIEW) {
        static uint32_t last;
        uint32_t now = millis();
        if (last && now - last < 1500) return ESP_ERR_INVALID_STATE;
        unsigned before = tones_sent;
        unsigned level = cmd == SPEAKER_BATTERY_PREVIEW ? WARNING_PREVIEW :
                         cmd == SPEAKER_SOFT ? TONE_SOFT :
                         cmd == SPEAKER_HIGH ? TONE_HIGH : cmd == SPEAKER_BOOST ? TONE_BOOST : atomic_load(&speaker_volume);
        if (!level) return ESP_ERR_INVALID_STATE;
        esp_err_t result = start_audio(level);
        if (result != ESP_OK) return result;
        last = now;
        for (unsigned i = 0; i < 120 && tone_active; ++i)
            vTaskDelay(pdMS_TO_TICKS(10));
        return tones_sent != before ? ESP_OK : ESP_FAIL;
    }
    if (cmd != PANEL_ON && cmd != PANEL_OFF) {
        if (disabled || tone_active) return ESP_ERR_INVALID_STATE;
        switch (cmd) {
        case LIGHT_DUTY: {
            unsigned clamped = value < LIGHT_MIN ? LIGHT_MIN : value > LIGHT_MAX ? LIGHT_MAX : value;
            target_duty = clamped;
            device_save_settings_debounced(LIGHT_DUTY, clamped);
            return ESP_OK;
        }
        case LIGHT_NIGHT_CMD: target_duty = 64; device_save_settings_debounced(cmd, 0); return ESP_OK;
        case LIGHT_LOW: target_duty = 256; device_save_settings_debounced(cmd, 0); return ESP_OK;
        case LIGHT_NORMAL: target_duty = LIGHT_DEFAULT; device_save_settings_debounced(cmd, 0); return ESP_OK;
        case LIGHT_PRISM: target_duty = LIGHT_MAX; device_save_settings_debounced(cmd, 0); return ESP_OK;
        case THEME_CLASSIC: target_theme = 0; device_save_settings_debounced(cmd, 0); break;
        case THEME_NIGHT: target_theme = 1; device_save_settings_debounced(cmd, 0); break;
        case THEME_WARM: target_theme = 2; device_save_settings_debounced(cmd, 0); break;
        case THEME_VIVID: target_theme = 3; device_save_settings_debounced(cmd, 0); break;
        case LINE_NORMAL: bold_lines = false; device_save_settings_debounced(cmd, 0); break;
        case LINE_BOLD: bold_lines = true; device_save_settings_debounced(cmd, 0); break;
        case WINDOW_50: lens_override = 50; device_save_settings_debounced(cmd, 0); break;
        case WINDOW_60: lens_override = 60; device_save_settings_debounced(cmd, 0); break;
        case WINDOW_70: lens_override = 70; device_save_settings_debounced(cmd, 0); break;
        case WINDOW_FULL: lens_override = 80; device_save_settings_debounced(cmd, 0); break;
        case THOUGHTS_ON: thoughts_enabled = true; device_save_settings_debounced(cmd, 0); break;
        case THOUGHTS_OFF: thoughts_enabled = false; device_save_settings_debounced(cmd, 0); break;
        case VIEW_AUTO: fixed_view = false; break;
        case VIEW_FIXED: fixed_view = true; local_wake_ap(); break;
        case FEED_TEST:
            if (!light_wanted || fixed_view || shutdown_anim_active) return ESP_ERR_INVALID_STATE;
            feed_pending = true;
            if (bgm_playing) start_audio(0);
            return ESP_OK;
        case TAP_GLASS:
            if (!light_wanted || fixed_view || shutdown_anim_active) return ESP_ERR_INVALID_STATE;
            tap_pending = true;
            return ESP_OK;
        case PREVIEW_BOOT:
            if (!reef_loaded || !scan_ok || shutdown_anim_active) return ESP_ERR_INVALID_STATE;
            fixed_view = false;
            wake_fade_active = false;
            poweroff_hold_cue = false;
            boot_anim_pending = true;
            if (!light_wanted || phase == D395_OFF) {
                light_wanted = true;
                for (unsigned n = 0; n < 65; ++n) {
                    if (phase != D395_OFF) return ESP_OK;
                    vTaskDelay(pdMS_TO_TICKS(10));
                }
                light_wanted = false;
                return ESP_ERR_TIMEOUT;
            }
            return ESP_OK;
        case PREVIEW_SHUTDOWN:
            if (!light_wanted || fixed_view || shutdown_anim_active) return ESP_ERR_INVALID_STATE;
            request_shutdown_outro();
            for (unsigned n = 0; n < 300; ++n) {
                if (phase == D395_OFF && !bgm_playing) return ESP_OK;
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            shutdown_anim_active = false;
            light_wanted = false;
            return ESP_OK;
        case DISPLAY_DEFAULTS:
            target_duty = LIGHT_DEFAULT;
            target_theme = 3;
            bold_lines = false;
            lens_override = 0;
            fixed_view = false;
            thoughts_enabled = true;
            device_save_settings_debounced(DISPLAY_DEFAULTS, 0);
            break;
        default: return ESP_ERR_INVALID_ARG;
        }
        redraw = true;
        return ESP_OK;
    }
    const bool on = cmd == PANEL_ON;
    if (on && (disabled || !reef_loaded || !scan_ok || tone_active)) return ESP_ERR_INVALID_STATE;
    if (on) {
        /* Smooth fade-in wake (resume live tank without replaying boot ceremony) */
        shutdown_anim_active = false;
        shutdown_anim_req = false;
        shutdown_dim_pct = 100;
        poweroff_hold_cue = false;
        wake_resume_pending = true;
        wake_fade_step = 0;
        wake_fade_active = true;
        light_wanted = true;
        for (unsigned n = 0; n < 65; ++n) {
            if (phase != D395_OFF) return ESP_OK;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        wake_fade_active = false;
        light_wanted = false;
        return ESP_ERR_TIMEOUT;
    }
    /* Direct instant sleep screen-off (matches short-press SW1!) */
    bgm_wanted = false;
    wake_fade_active = false;
    shutdown_anim_active = false;
    poweroff_hold_cue = false;
    light_wanted = false;
    for (unsigned n = 0; n < 50; ++n) {
        if (phase == D395_OFF && !bgm_playing) return ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return ESP_ERR_TIMEOUT;
}
#endif

void app_main(void) {
    gpio_set_level(GPIO_NUM_41, 0);
    gpio_set_direction(GPIO_NUM_41, GPIO_MODE_OUTPUT);
#ifdef AQUARIUM_LOCAL_OTA
    audio_idle();
    device_battery_warning_handler(start_battery_warning);
    device_release_to_stop_handler(on_hold_poweroff_cue);
    device_before_stop_handler(run_poweroff_animation);
#endif
    device_start();
#ifdef AQUARIUM_LOCAL_OTA
    {
        TankSettings saved = device_settings();
        target_duty = saved.duty;
        target_theme = saved.theme;
        bold_lines = saved.bold != 0;
        lens_override = saved.lens;
        thoughts_enabled = saved.thoughts != 0;
        speaker_volume = saved.volume;
        unmuted_volume = saved.unmuted;
        ESP_LOGI(TAG, "loaded prefs: duty=%u theme=%u lens=%u bold=%u thoughts=%u vol=%u ap_auto=%u",
                 saved.duty, saved.theme, saved.lens, saved.bold, saved.thoughts, saved.volume, saved.ap_auto);
    }
    // Keep the first AP beacons separate from LCD initialization.
    vTaskDelay(pdMS_TO_TICKS(650));
    local_asset_hooks(prepare_asset, reload_asset, validate_asset);
    if (!tank_assets_init()) ESP_LOGE(TAG, "Shared assets unavailable; check USB layout");
    bool have_pixels = reload_asset(ASSET_ROLE_REEF);
    bool have_bgm = reload_asset(ASSET_ROLE_BGM);
    ESP_LOGI(TAG, "shared assets ready: reef=%d (frames=%u) | bgm=%d (tracks=%u)",
             have_pixels, reef.frames, have_bgm, bgm.tracks);
#elif defined(TANK_PANEL)
    projection.background = heap_caps_malloc(366 * 376 * 2, MALLOC_CAP_SPIRAM);
    bool have_pixels = projection.background != NULL;
#else
    scene = heap_caps_malloc(480 * 480 * 2, MALLOC_CAP_SPIRAM);
    bool have_pixels = scene != NULL;
#endif
#ifdef AQUARIUM_LOCAL_OTA
    snapshots = xQueueCreate(1, sizeof(uint32_t));
#else
    snapshots = xQueueCreate(1, sizeof(World));
#endif
    frame_done = xSemaphoreCreateBinary();
#ifdef AQUARIUM_LOCAL_OTA
    // Keep HTTP OTA recovery reachable even if the decoupled reef asset is blank/corrupt!
    bool ok = snapshots && frame_done;
    if (ok) ok = xTaskCreatePinnedToCore(render, "aquarium", 8192, NULL, 3, NULL, 1) == pdPASS;
    if (ok) {
        local_outputs(output_control, output_status);
        display_init();
        if (have_pixels) {
            const uint32_t first = REEF_HOLD;
            xQueueOverwrite(snapshots, &first);
            for (unsigned n = 0; n < 100 && !disabled && (!rendered || !vsyncs); ++n)
                vTaskDelay(pdMS_TO_TICKS(20));
            ok = !disabled && atomic_load(&rendered) && atomic_load(&vsyncs);
        } else {
            for (unsigned n = 0; n < 100 && !disabled && !vsyncs; ++n)
                vTaskDelay(pdMS_TO_TICKS(20));
            ok = !disabled && atomic_load(&vsyncs);
        }
    }
#else
    bool ok = have_pixels && snapshots && frame_done;
    if (ok) ok = init_lcd() == ESP_OK &&
                 xTaskCreatePinnedToCore(render, "aquarium", 4608, NULL, 3, NULL, 1) == pdPASS;
    if (ok) ok = init_audio() == ESP_OK && xTaskCreate(sound, "splash", 4096, NULL, 4, &sound_task) == pdPASS;
#endif
    device_ready(ok);
    if (!ok) {
        ESP_LOGE(TAG, "tank initialization failed");
        return;
    }
#ifdef AQUARIUM_LOCAL_OTA
    // Request playback once with Holographic Boot Intro when animation assets are mounted.
    if (reef_loaded && device_is_ready() && !device_maintenance() && !device_stopping() && !disabled) {
        boot_anim_pending = true;
        light_wanted = true;
    }
    ESP_LOGI(TAG, "RGB ready, reef_loaded=%d automatic playback requested=%d",
             (int)reef_loaded, (int)light_wanted);
#else
    ESP_LOGI(TAG, "RGB ready, D395 backlight OFF");
#endif
#ifdef TANK_COLOR_TEST
    display_init();
#endif
#ifdef AQUARIUM_LOCAL_OTA
    ReefClock clock = {0};
    int64_t warmup = 0;
#else
    static World world;
    world_init(&world, 1);
    int64_t next = esp_timer_get_time();
    unsigned present = 0;
#endif
    while (!device_stopping()) {
        int64_t time = esp_timer_get_time();
#ifndef AQUARIUM_LOCAL_OTA
        if (time >= next) {
            next += 16667;
            if (time - next > 100000)
                next = time + 16667;
            world_step(&world, millis());
            bool animate = !device_maintenance();
            if (animate && !present)
                xQueueOverwrite(snapshots, &world);
            present = animate ? (present + 1) % 2 : 0;
        }
#else
        const unsigned mode = phase;
        const bool active = reef_loaded && !device_maintenance() && light_wanted;
        const bool playing = active && mode == D395_SCENE && !fixed_view;
        uint32_t tick;
        if (reef_loaded && !rendered && !device_maintenance() && time >= warmup) {
            // Booted in asset recovery mode and reef was just hot-loaded via Wi-Fi OTA!
            tick = REEF_HOLD;
            xQueueOverwrite(snapshots, &tick);
            warmup = time + 40000;
        } else if (reef_loaded && reef_due(&clock, time, playing, reef.cycle, &tick)) {
            xQueueOverwrite(snapshots, &tick);
        } else if (active && !playing && (mode == D395_OFF || redraw) && time >= warmup) {
            tick = REEF_HOLD;
            xQueueOverwrite(snapshots, &tick);
            warmup = time + 40000;
        }
        if (bgm_wanted && active && mode != D395_OFF && !bgm_playing && !i2s_busy &&
            !device_battery_low() && !audio_error && atomic_load(&speaker_volume) > 0) {
            start_bgm();
        }
#endif
        vTaskDelay(pdMS_TO_TICKS(3));
    }
#ifndef AQUARIUM_LOCAL_OTA
    i2s_channel_disable(tx);
#endif
}
