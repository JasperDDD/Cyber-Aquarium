#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

enum { COLOR_TEST_MS = 20000, LIGHT_MIN = 32, LIGHT_NIGHT = 32, LIGHT_DEFAULT = 1024, LIGHT_MAX = 1024,
       LIGHT_LOW_BATTERY_MAX = 64,
       SLEEP_FADE_STEPS = 14, WAKE_FADE_STEPS = 12,
       TONE_LEAD = 1280, TONE_NOTE = 3840, TONE_PAUSE = 1920, TONE_DRAIN = 960,
       TONE_SAMPLES = TONE_LEAD + 2 * TONE_NOTE + TONE_PAUSE,
       TONE_SOFT = 25, TONE_STANDARD = 50, TONE_HIGH = 75, TONE_MAX = 100, TONE_BOOST = 125,
       ALERT_NOTE = 1920, ALERT_PAUSE = 1600,
       ALERT_SAMPLES = TONE_LEAD + 2 * ALERT_NOTE + ALERT_PAUSE };

// Each GDMA buffer contains whole lines. The LCD always gets all 480
// columns, but only the projected window needs to be fetched from PSRAM.
static inline void d395_lines(uint16_t *out, const uint16_t *frame, int first, int rows,
                             int width, int height) {
    memset(out, 0, rows * 480 * sizeof(*out));
    if (!frame) return;
    int x = (480 - width) / 2, top = (480 - height) / 2;
    int end = first + rows < top + height ? first + rows : top + height;
    for (int y = first > top ? first : top; y < end; y++) {
        memcpy(out + (y - first) * 480 + x, frame + y * 480 + x, width * sizeof(*out));
    }
}

// An automatic warning may coexist with an already dimmed panel. Manual
// previews and standalone effects must still wait for a fully dark display.
static inline bool panel_allows_cue(bool automatic, unsigned duty, bool transitioning,
                                    bool wanted, bool off) {
    return automatic ? (!transitioning && duty <= LIGHT_LOW_BATTERY_MAX) : (!wanted && off);
}

// Called by the 50 ms display timer. Keep the panel dark until two new
// buffer swaps have crossed VSYNC. The first picture has then scanned out.
typedef struct {
    uint32_t first_frame, last_frame, last_change, last_step;
    unsigned duty;
    bool requested;
} LightSequence;

static inline void light_control(LightSequence *s, uint32_t now, uint32_t frames, bool wanted,
                               bool fixed, unsigned target) {
    if (!target) target = 128;
    else if (target < LIGHT_MIN) target = LIGHT_MIN;
    else if (target > LIGHT_MAX) target = LIGHT_MAX;
    if (!wanted) {
        *s = (LightSequence){0};
        return;
    }
    if (!s->requested) {
        *s = (LightSequence){.requested = true, .first_frame = frames, .last_frame = frames,
                             .last_change = now};
        return;
    }
    if (frames != s->last_frame) {
        s->last_frame = frames;
        s->last_change = now;
    }
    if (s->duty && fixed) s->last_change = now;
    if (now - s->last_change >= 500) {
        *s = (LightSequence){0};
    } else if (!s->duty) {
        if (frames - s->first_frame >= 2) {
            s->last_step = now;
            s->duty = target < 64 ? target : 64;
        }
    } else if (s->duty != target && now - s->last_step >= 50) {
        s->last_step = now;
        if (s->duty < target) {
            unsigned step = target - s->duty;
            s->duty += step < 64 ? step : 64;
        } else {
            unsigned step = s->duty - target;
            s->duty -= step < 64 ? step : 64;
        }
    }
}

// Default level for the original light-sequence tests.
static inline void light_step(LightSequence *s, uint32_t now, uint32_t frames, bool wanted) {
    light_control(s, now, frames, wanted, false, 128);
}

// Circadian night-dimming target helper for ESP32-S3 dark-room comfort & battery savings.
// Preserves legacy light_control() / light_step() contracts untouched.
static inline unsigned light_target_for_hour(unsigned hour, unsigned base_target, bool low_battery) {
    unsigned h = hour % 24u;
    if (low_battery) return LIGHT_NIGHT;
    if (h >= 21u || h < 5u) return base_target > 64u ? 64u : LIGHT_NIGHT;
    if (h == 5u || h >= 18u) return base_target > 128u ? 128u : base_target;
    return base_target;
}

// Perceptually smooth quadratic fade-out / fade-in targets for Sleep & Wake (50 ms timer ticks).
// Returns 0 once step >= SLEEP_FADE_STEPS (caller finishes off after duty reaches LIGHT_MIN).
static inline unsigned light_sleep_fade_target(unsigned base_target, unsigned step) {
    if (base_target < LIGHT_MIN) base_target = LIGHT_MIN;
    if (base_target > LIGHT_MAX) base_target = LIGHT_MAX;
    if (step >= SLEEP_FADE_STEPS) return LIGHT_MIN;
    unsigned rem = SLEEP_FADE_STEPS - step;
    unsigned val = (base_target * rem * rem) / (SLEEP_FADE_STEPS * SLEEP_FADE_STEPS);
    return val < LIGHT_MIN ? LIGHT_MIN : val;
}

static inline unsigned light_wake_fade_target(unsigned base_target, unsigned step) {
    if (base_target < LIGHT_MIN) base_target = LIGHT_MIN;
    if (base_target > LIGHT_MAX) base_target = LIGHT_MAX;
    if (step >= WAKE_FADE_STEPS) return base_target;
    unsigned val = LIGHT_MIN + ((base_target - LIGHT_MIN) * step * step) / (WAKE_FADE_STEPS * WAKE_FADE_STEPS);
    return val < LIGHT_MIN ? LIGHT_MIN : val > base_target ? base_target : val;
}

// Map the previous three digital tone levels to 25%, 50% and 75%.
// This is a software scale. Full slider travel is still -12 dBFS peak.
static inline unsigned volume_peak(unsigned level) {
    static const unsigned peak[] = {0, 512, 2048, 4096, 8192, 16384};
    if (level > TONE_BOOST) return 0;
    if (level == TONE_BOOST) return peak[5];
    unsigned i = level / 25;
    return peak[i] + (peak[i+1] - peak[i]) * (level % 25) / 25;
}

static inline int16_t volume_sample(int16_t pcm, unsigned level) {
    int scaled = (int)pcm * (int)volume_peak(level) / 2048;
    return scaled > 16384 ? 16384 : scaled < -16384 ? -16384 : (int16_t)scaled;
}

// 16 kHz, dual mono. Give the amplifier 80 ms of clocks with zero data.
// Preview rises (2 x 240 ms, 120 ms pause). Low battery falls from
// 1.5 kHz to 1 kHz (2 x 120 ms, 100 ms pause). Both have 10 ms ramps.
// Peaks are digital amplitudes, not power at the speaker terminals.
static inline int16_t sine32(unsigned phase) {
    static const int16_t wave[32] = {
        0, 100, 196, 284, 362, 426, 473, 502, 512, 502, 473, 426, 362, 284, 196, 100,
        0,-100,-196,-284,-362,-426,-473,-502,-512,-502,-473,-426,-362,-284,-196,-100
    };
    return wave[phase%32];
}
static inline int16_t tone_sample(unsigned n, unsigned level, bool warning) {
    const unsigned note = warning ? ALERT_NOTE : TONE_NOTE;
    const unsigned pause = warning ? ALERT_PAUSE : TONE_PAUSE;
    if (n < TONE_LEAD || n >= TONE_LEAD + 2 * note + pause) return 0;
    n -= TONE_LEAD;
    unsigned step = warning ? 3 : 2;
    if (n >= note + pause) {
        n -= note + pause;
        step = warning ? 2 : 3;
    } else if (n >= note) {
        return 0;
    }
    unsigned ramp = n < 160 ? n : note - 1 - n;
    if (ramp > 160) ramp = 160;
    if (warning && level > TONE_MAX) level = TONE_MAX;
    return (int16_t)(sine32(n*step) * (int)volume_peak(level) * (int)ramp / (160 * 512));
}
// A rising bubble, a softer second bubble for visits, or a short footstep.
// Short clock lead for action cues; keep the trailing DMA drain.
enum { FX_LEAD=480, FX_LENGTH=3840, FX_SOLO=1, FX_VISIT, FX_STEP, FX_WATER };
static inline int16_t effect_sample(unsigned i, unsigned kind, unsigned volume) {
    if (i<FX_LEAD || i>=FX_LEAD+FX_LENGTH || !volume) return 0;
    unsigned t=i-FX_LEAD;
    bool second=t>=1920;
    if (second && kind!=FX_VISIT) return 0;
    if (second) t-=1920;
    unsigned length=kind==FX_STEP ? 960 : 1840;
    if (t>=length) return 0;
    unsigned f=kind==FX_STEP ? 390 : kind==FX_WATER ? 680 : second ? 1300 : 900;
    unsigned phase=(t*f+t*t/6)/500;
    unsigned gain=t<96 ? t*256/96 : (length-t)*256/(length-96);
    unsigned peak=volume_peak(volume>75 ? 75 : volume);
    if (kind==FX_WATER || second) peak/=2;
    return (int16_t)(sine32(phase)*(int)peak*(int)gain/(512*256));
}
static inline int16_t preview_sample(unsigned n, unsigned level) {
    return tone_sample(n, level, false);
}

enum { D395_BARS, D395_STILL, D395_SCENE, D395_OFF };

static inline unsigned d395_phase(uint32_t elapsed_ms)
{
    if (elapsed_ms < 2000) return D395_BARS;
    if (elapsed_ms < 6000) return D395_STILL;
    return elapsed_ms < COLOR_TEST_MS ? D395_SCENE : D395_OFF;
}
