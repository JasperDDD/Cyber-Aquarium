#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    PANEL_ON, PANEL_OFF, SPEAKER_TONE, SPEAKER_SOFT, SPEAKER_HIGH, SPEAKER_BOOST,
    LIGHT_LOW, LIGHT_NORMAL, LIGHT_PRISM, LINE_NORMAL, LINE_BOLD, WINDOW_50, WINDOW_60,
    VIEW_AUTO, VIEW_FIXED, DISPLAY_DEFAULTS, SPEAKER_VOLUME, SPEAKER_BATTERY_PREVIEW,
    SET_TIMER, SET_ECO, SET_AUTO, SET_FX, SET_DOUBLE, SET_TRIPLE, SET_AP_AUTO,
    TOGGLE_MUTE, CYCLE_LIGHT, USER_DEFAULTS, SET_AMBIENT, FEED_TEST,
    LIGHT_NIGHT_CMD, THEME_CLASSIC, THEME_NIGHT, THEME_WARM, THEME_VIVID, TAP_GLASS,
    BGM_ON, BGM_OFF, BGM_NEXT, WINDOW_70, WINDOW_FULL, THOUGHTS_ON, THOUGHTS_OFF, LIGHT_DUTY,
    PREVIEW_BOOT, PREVIEW_SHUTDOWN, AP_AUTO_ON, AP_AUTO_OFF, AP_WAKE,
    BGM_TOGGLE, RESTORE_VOLUME
} OutputCommand;

enum { KEY_LIGHT, KEY_BGM_TOGGLE, KEY_ECO, KEY_HOTSPOT, KEY_NEXT_TRACK, KEY_NONE_ASSIGNED };
enum { TANK_SETTINGS_SCHEMA = 2, AP_IDLE_SLEEP_MS = 180000 };

// Explicit schema=2 NVS blob persisting 5%-100% brightness, theme, window, thoughts, volume & AP sleep.
typedef struct {
    uint8_t  schema, timer, lens, bold, fixed, volume, unmuted;
    uint8_t  eco, automatic, effects, double_key, triple_key, ap_auto, ambient;
    uint8_t  theme, thoughts;
    uint16_t duty;
} TankSettings;

static inline TankSettings tank_defaults(void) {
    return (TankSettings){
        .schema = TANK_SETTINGS_SCHEMA, .timer = 5,
        .duty = 1024, .theme = 3, .bold = 0, .lens = 0, .fixed = 0, .thoughts = 1,
        .volume = 50, .unmuted = 50, .ap_auto = 1,
        .double_key = KEY_BGM_TOGGLE, .triple_key = KEY_NEXT_TRACK,
    };
}
static inline bool settings_valid(TankSettings p) {
    return p.schema == TANK_SETTINGS_SCHEMA && p.timer < 6 &&
           p.duty >= 32 && p.duty <= 1024 &&
           (!p.lens || p.lens == 50 || p.lens == 60 || p.lens == 70 || p.lens == 80) &&
           p.theme <= 3 && p.thoughts <= 1 &&
           p.volume <= 100 && p.unmuted > 0 && p.unmuted <= 100 &&
           p.bold <= 1 && p.fixed <= 1 && p.eco <= 1 &&
           p.automatic <= 1 && p.effects <= 1 && p.ambient <= 1 && p.ap_auto <= 1 &&
           p.double_key <= KEY_NONE_ASSIGNED && p.triple_key <= KEY_NONE_ASSIGNED;
}
static inline bool settings_change(TankSettings *p, OutputCommand cmd, unsigned value) {
    TankSettings n = *p;
    switch (cmd) {
        case SET_TIMER: if (value >= 6) return false; n.timer = (uint8_t)value; break;
        case SET_ECO: if (value > 1) return false; n.eco = (uint8_t)value; break;
        case SET_AUTO: if (value > 1) return false; n.automatic = (uint8_t)value; break;
        case SET_FX: if (value > 1) return false; n.effects = (uint8_t)value; break;
        case SET_AMBIENT: if (value > 1) return false; n.ambient = (uint8_t)value; break;
        case SET_AP_AUTO: if (value > 1) return false; n.ap_auto = (uint8_t)value; break;
        case AP_AUTO_ON: n.ap_auto = 1; break;
        case AP_AUTO_OFF: n.ap_auto = 0; break;
        case SET_DOUBLE: if (value > KEY_NONE_ASSIGNED) return false; n.double_key = (uint8_t)value; break;
        case SET_TRIPLE: if (value > KEY_NONE_ASSIGNED) return false; n.triple_key = (uint8_t)value; break;
        case TOGGLE_MUTE: n.volume = n.volume ? 0 : n.unmuted; break;
        case RESTORE_VOLUME: if (!n.volume) n.volume = n.unmuted; break;
        case CYCLE_LIGHT: n.duty = n.duty >= 1024 ? 256 : (n.duty + 256 > 1024 ? 1024 : n.duty + 256); break;
        case SPEAKER_VOLUME:
            if (value > 100) return false;
            n.volume = (uint8_t)value;
            if (value > 0) n.unmuted = (uint8_t)value;
            break;
        case LIGHT_DUTY:
            if (value < 32 || value > 1024) return false;
            n.duty = (uint16_t)value;
            break;
        case LIGHT_NIGHT_CMD: n.duty = 64; break;
        case LIGHT_LOW: n.duty = 256; break;
        case LIGHT_NORMAL: n.duty = 1024; break;
        case LIGHT_PRISM: n.duty = 1024; break;
        case THEME_CLASSIC: n.theme = 0; break;
        case THEME_NIGHT: n.theme = 1; break;
        case THEME_WARM: n.theme = 2; break;
        case THEME_VIVID: n.theme = 3; break;
        case LINE_NORMAL: n.bold = 0; break;
        case LINE_BOLD: n.bold = 1; break;
        case WINDOW_50: n.lens = 50; break;
        case WINDOW_60: n.lens = 60; break;
        case WINDOW_70: n.lens = 70; break;
        case WINDOW_FULL: n.lens = 80; break;
        case THOUGHTS_ON: n.thoughts = 1; break;
        case THOUGHTS_OFF: n.thoughts = 0; break;
        case VIEW_AUTO: n.fixed = 0; break;
        case VIEW_FIXED: n.fixed = 1; break;
        case DISPLAY_DEFAULTS:
            n.duty = 1024; n.theme = 3; n.lens = 0; n.bold = 0; n.fixed = 0; n.thoughts = 1;
            break;
        case USER_DEFAULTS: n = tank_defaults(); break;
        default: return false;
    }
    if (!settings_valid(n)) return false;
    *p = n;
    return true;
}
static inline uint32_t light_limit_ms(TankSettings p, bool low) {
    static const uint16_t seconds[]={20,60,300,600,1800,0};
    return low || p.timer>=6 ? 20000u : 1000u*seconds[p.timer];
}
typedef enum { MUSIC_BLOCKED, MUSIC_PLAY, MUSIC_PAUSE, MUSIC_SKIP } MusicAction;

// Use the requested state while the I2S worker is starting or fading out.
// A muted player needs a play command, even when it was previously enabled.
static inline MusicAction music_action(OutputCommand cmd, bool wanted, bool playing,
                                       unsigned volume, bool low) {
    bool enabled = wanted && volume != 0;
    if (cmd == BGM_OFF || (cmd == BGM_TOGGLE && enabled)) return MUSIC_PAUSE;
    if (low) return MUSIC_BLOCKED;
    if (cmd == BGM_NEXT && enabled && playing) return MUSIC_SKIP;
    if (cmd == BGM_NEXT || cmd == BGM_TOGGLE || cmd == BGM_ON) return MUSIC_PLAY;
    return MUSIC_BLOCKED;
}

typedef struct { uint32_t last; unsigned count; } ButtonClicks;
static inline unsigned collect_clicks(ButtonClicks *b, uint32_t now, bool click, bool held) {
    if (click) {
        b->last=now;
        if (b->count<6) b->count++;
    }
    if (!b->count || held || now-b->last<360) return 0;
    unsigned count=b->count;
    b->count=0;
    return count;
}
