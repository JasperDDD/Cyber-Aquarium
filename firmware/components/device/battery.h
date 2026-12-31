#pragma once
#include <stdbool.h>
#include <stdint.h>

// BAT2+ has a divided battery terminal, no fuel gauge or charge-status GPIO.
// This estimate assumes a single 4.20 V Li-ion cell at rest.
static inline unsigned battery_percent(int mv) {
    static const struct { int mv, percent; } curve[] = {
        {3300,0}, {3500,5}, {3600,10}, {3700,25}, {3750,40}, {3800,50},
        {3850,60}, {3900,70}, {4000,80}, {4100,90}, {4200,100},
    };
    if (mv <= curve[0].mv) return 0;
    for (unsigned i = 1; i < sizeof(curve)/sizeof(curve[0]); i++) {
        if (mv > curve[i].mv) continue;
        int span = curve[i].mv - curve[i-1].mv;
        int rise = curve[i].percent - curve[i-1].percent;
        return curve[i-1].percent + ((mv - curve[i-1].mv) * rise + span/2) / span;
    }
    return 100;
}

enum { BAT_WINDOW = 5, BAT_BURST = 12, BAT_OVERSAMPLE = 16, BAT_TRIM = 2,
       BAT_LOW_MV = 3600, BAT_RECOVER_MV = 3700,
       BAT_CRITICAL_MV = 3300, BAT_HOLD_MS = 20000, BAT_MAX_GAP_MS = 2500,
       BAT_WARN_DELAY_MS = 15000, BAT_WARN_REBOUND_MV = 20,
       BAT_WARN_URGENT_MV = 3500,
       BAT_WARN_COOLDOWN_MS = 120000, BAT_WARN_URGENT_MS = 60000,
       BAT_DISPLAY_FALL_MS = 12000, BAT_DISPLAY_RISE_MS = 30000,
       BAT_DISPLAY_RESET_MS = 10000 };

// One group of ADC1 readings. pin_* is at GPIO3, not at the battery.
typedef struct {
    const char *error;
    int code;
    unsigned raw_min, raw_max, pin_min, pin_max, pin_mv, cluster_mv;
    int unfiltered_min, unfiltered_max;
    int cell_mv;
} BatteryBurst;

static inline void battery_sort(int *v, unsigned count) {
    for (unsigned i=1; i<count; ++i) {
        int x=v[i];
        unsigned j=i;
        while (j && v[j-1]>x) {
            v[j]=v[j-1];
            j--;
        }
        v[j]=x;
    }
}

// Average in the ADC domain before applying calibration. A single ADC
// conversion on BAT2+ can differ by tens of mV even at steady input.
static inline int battery_trimmed_mean(int raw[BAT_OVERSAMPLE]) {
    battery_sort(raw,BAT_OVERSAMPLE);
    int sum=0;
    for (unsigned i=BAT_TRIM; i<BAT_OVERSAMPLE-BAT_TRIM; ++i) sum+=raw[i];
    const int kept=BAT_OVERSAMPLE-2*BAT_TRIM;
    return (sum+kept/2)/kept;
}

// Use the central pair of calibrated means. Require at least 10 of 12
// means in a 24 mV band. Never average away a rail-to-rail excursion.
static inline void battery_reduce(BatteryBurst *g, int pin[BAT_BURST]) {
    battery_sort(pin, BAT_BURST);
    g->pin_min=pin[0];
    g->pin_max=pin[BAT_BURST-1];
    int middle=pin[BAT_BURST/2-1]+pin[BAT_BURST/2];
    g->pin_mv=(middle+1)/2;
    g->cell_mv=(middle*23+3)/6;
    unsigned span=g->pin_max-g->pin_min;
    g->cluster_mv=span;
    for (unsigned i=0; i<=2; i++) {
        unsigned width=pin[i+BAT_BURST-3]-pin[i];
        if (width<g->cluster_mv) g->cluster_mv=width;
    }
    if (g->unfiltered_max-g->unfiltered_min>200 || span>80 || g->cluster_mv>24)
        g->error="noisy";
    else if (g->cell_mv<2500 || g->cell_mv>4300) g->error="range";
}

typedef struct {
    int mv;  // Five-sample terminal voltage for all protection decisions. Zero = unknown.
    int estimate_mv;  // Smoothed voltage for the displayed percentage only.
    bool sampling, low, critical;
    uint32_t sampled_at, critical_since;
    BatteryBurst burst;
    const char *reason;
    unsigned groups, wide, rejected, valid;
    int window_min, window_max;
    unsigned warn_wait_s, warn_cooldown_s, warn_interval_s;
    bool warn_due;
} BatteryStatus;

typedef struct {
    BatteryStatus status;
    int recent[BAT_WINDOW];
    unsigned count, next;
    bool timing_warning, cooling;
    uint32_t warn_since, warn_started;
    int32_t display_uv;
    uint32_t last_valid_at;
} BatteryMonitor;

// The display follows the measured voltage, without assuming charger presence,
// cell capacity or a fixed load drop. Slow the upward recovery after load removal.
// Preserve sub-mV changes in the accumulator so a slow discharge cannot stall.
static inline void battery_display_tick(BatteryMonitor *b, uint32_t now) {
    BatteryStatus *s = &b->status;
    uint32_t dt = now - b->last_valid_at;
    int32_t target = s->mv * 1000;
    if (!b->display_uv || dt >= BAT_DISPLAY_RESET_MS) {
        b->display_uv = target;
    } else {
        // A short invalid interval contributes no extra weight to the next sample.
        if (dt > BAT_MAX_GAP_MS) dt = 1000;
        int32_t diff = target - b->display_uv;
        uint32_t tau = diff < 0 ? BAT_DISPLAY_FALL_MS : BAT_DISPLAY_RISE_MS;
        b->display_uv += (int32_t)((int64_t)diff * dt / (tau + dt));
    }
    b->last_valid_at = now;
    // Don't keep displaying a high reserve after crossing a low-voltage boundary.
    // Let the display recover gradually, independently of the 3.70 V safety latch.
    int cap = s->mv <= BAT_CRITICAL_MV ? BAT_CRITICAL_MV :
              s->mv <= BAT_WARN_URGENT_MV ? BAT_WARN_URGENT_MV :
              s->mv <= BAT_LOW_MV ? BAT_LOW_MV : 4300;
    if (b->display_uv > cap * 1000) b->display_uv = cap * 1000;
    s->estimate_mv = (b->display_uv + 500) / 1000;
}

// Shorter intervals at severe low voltage still require a full minute between
// accepted requests. Mute, output contention and noisy input never consume one.
static inline unsigned battery_warning_interval_ms(int mv) {
    return mv > 0 && mv <= BAT_WARN_URGENT_MV ? BAT_WARN_URGENT_MS : BAT_WARN_COOLDOWN_MS;
}

static inline void battery_warning_tick(BatteryMonitor *b, uint32_t now) {
    BatteryStatus *s = &b->status;
    uint32_t elapsed = now - b->warn_started;
    unsigned interval = battery_warning_interval_ms(s->mv);
    s->warn_interval_s = interval / 1000;
    if (elapsed >= BAT_WARN_COOLDOWN_MS) b->cooling = false;
    s->warn_cooldown_s = b->cooling && elapsed < interval ? (interval - elapsed + 999) / 1000 : 0;
    s->warn_due = false;
    s->warn_wait_s = 0;
    // Enter at 3.60 V. Once counting, tolerate small rebounds from ADC noise
    // or reduced load without repeatedly resetting the 15 s confirmation.
    int limit = BAT_LOW_MV + (b->timing_warning ? BAT_WARN_REBOUND_MV : 0);
    if (!s->low || s->sampling || s->mv > limit || s->mv <= BAT_CRITICAL_MV ||
        s->burst.cell_mv <= BAT_CRITICAL_MV || now - s->sampled_at > BAT_MAX_GAP_MS) {
        b->timing_warning = false;
        return;
    }
    if (!b->timing_warning) {
        b->warn_since = now;
        b->timing_warning = true;
    }
    elapsed = now - b->warn_since;
    if (elapsed < BAT_WARN_DELAY_MS)
        s->warn_wait_s = (BAT_WARN_DELAY_MS - elapsed + 999)/1000;
    else
        s->warn_due = !s->warn_cooldown_s;
}

// Called only after the audio task has accepted the cue.
static inline void battery_warning_started(BatteryMonitor *b, uint32_t now) {
    b->cooling = true;
    b->warn_started = now;
    b->status.warn_cooldown_s = battery_warning_interval_ms(b->status.mv) / 1000;
    b->status.warn_due = false;
}

// One short ADC burst per second. An unpopulated J2 can swing from zero
// to charge voltage, so reject the whole window when its range is too wide.
static inline void battery_sample(BatteryMonitor *b, uint32_t now, int mv) {
    BatteryStatus *s = &b->status;
    if (now - s->sampled_at > BAT_MAX_GAP_MS) {
        b->count = b->next = 0;
        b->display_uv = 0;
        s->critical = false;
        b->timing_warning = false;
    }
    s->sampled_at = now;
    b->recent[b->next] = mv;
    b->next = (b->next + 1) % BAT_WINDOW;
    if (b->count < BAT_WINDOW) b->count++;
    s->sampling = b->count < BAT_WINDOW;
    s->mv = s->estimate_mv = 0;
    s->reason="sampling";
    s->valid=0;
    s->window_min=s->window_max=0;
    int sorted[BAT_WINDOW];
    for (unsigned i = 0; i < b->count; i++) {
        int v = b->recent[i];
        if (v>=2500 && v<=4300) sorted[s->valid++]=v;
    }
    if (s->valid) {
        battery_sort(sorted,s->valid);
        s->window_min=sorted[0];
        s->window_max=sorted[s->valid-1];
    }
    if (s->sampling) return;
    if (s->valid < BAT_WINDOW || s->window_max - s->window_min > 180) {
        // Never initiate a shutdown from invalid data, nor clear a known low.
        s->reason = s->valid < BAT_WINDOW ? "recovering" : "swing";
        s->critical = false;
        return;
    }
    s->reason="ok";
    s->mv = sorted[BAT_WINDOW/2];
    battery_display_tick(b, now);
    if (s->mv <= BAT_LOW_MV) s->low = true;
    if (s->mv >= BAT_RECOVER_MV) s->low = false;
    if (s->mv <= BAT_CRITICAL_MV && mv <= BAT_CRITICAL_MV) {
        if (!s->critical) s->critical_since = now;
        s->critical = true;
    } else {
        s->critical = false;
    }
}

static inline void battery_record(BatteryMonitor *b, uint32_t now, BatteryBurst g) {
    BatteryStatus *s=&b->status;
    s->groups++;
    if (g.pin_max-g.pin_min>24) s->wide++;
    if (g.error) s->rejected++;
    s->burst=g;
    battery_sample(b,now,g.error ? -1 : g.cell_mv);
    if (g.error) s->reason=g.error;
    battery_warning_tick(b,now);
}

static inline bool battery_shutdown_due(BatteryStatus s, uint32_t now) {
    return s.critical && now - s.sampled_at <= BAT_MAX_GAP_MS &&
           now - s.critical_since >= BAT_HOLD_MS;
}

// A USB-only tank must still be serviceable with explicit stable USB
// confirmation. Invalid samples never override a previously observed low.
static inline bool battery_ota_blocked(BatteryStatus s) {
    return s.sampling || s.low;
}
