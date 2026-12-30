#pragma once
/*
 * Real-Time Freestanding C99/C11 A2E/A3 Holographic Seabed Vector Engine
 * ======================================================================
 * Renders the complete dynamic ecology (dyn_bg + dyn_fg) directly onto an
 * 8-bit palette-indexed canvas at ANY native resolution (300x308, 366x376,
 * 432x444, 480x480) with zero external dependencies (no libm, no malloc).
 *
 * Compiles cleanly under:
 *   - ESP32-S3 Xtensa GCC (-O2/-O3, single-precision hardware FPU)
 *   - Host GCC/Clang (-std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined)
 *   - clang --target=wasm32 -O3 -ffreestanding -fno-builtin -Wall -Wextra -Werror
 *
 * Canvas pixel codes:
 *   0      : #000000 unlit transparent/black (also writes opaque occlusion)
 *   1..16  : palette slot 0..15 (automatically follows all 3 circadian themes!)
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Precomputed projected bubble record (8 bytes, 300x308 logical space in Q4). */
typedef struct {
    int16_t  x_q4;     /* projected x * 16 in [0..300] logical aperture */
    int16_t  y_q4;     /* projected y * 16 in [0..308] logical aperture */
    uint8_t  r_q4;     /* projected r * 16 */
    uint8_t  scale_q8; /* scale * 255 (0..255) */
    uint8_t  source;   /* emitter 0..3: 0=leftNear, 1&2=rockPlane, 3=rightFar */
    uint8_t  flags;    /* bit 0: micro-bubble; bit 1: double-ring surface ripple */
} Aqd6Bubble;

#define RW_PI   3.14159265358979323846f
#define RW_TAU  6.28318530717958647692f
#define RW_HALF_PI 1.57079632679489661923f

/* ---- Freestanding single-precision math (no libm required for wasm32!) ---- */

static inline float rw_fabsf(float x) { return x < 0.0f ? -x : x; }
static inline float rw_minf(float a, float b) { return a < b ? a : b; }
static inline float rw_maxf(float a, float b) { return a > b ? a : b; }
static inline float rw_clampf(float x, float a, float b) {
    return x < a ? a : (x > b ? b : x);
}
static inline float rw_mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float rw_smooth(float t) {
    float u = rw_clampf(t, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
static inline int32_t rw_floori(float x) {
    int32_t i = (int32_t)x;
    return (x < (float)i) ? (i - 1) : i;
}
static inline int32_t rw_roundi(float x) {
    return x >= 0.0f ? (int32_t)(x + 0.5f) : (int32_t)(x - 0.5f);
}
static inline float rw_fmod_pos(float x, float m) {
    float q = (float)rw_floori(x / m);
    float r = x - q * m;
    if (r < 0.0f) r += m;
    if (r >= m) r -= m;
    return r;
}

static inline float rw_sinf(float x) {
    /* Range-reduce to [-PI, PI], fold to [-PI/2, PI/2], 9th-order minimax poly (< 1e-6 err) */
    int32_t k = rw_floori((x + RW_PI) * (1.0f / RW_TAU));
    x -= (float)k * RW_TAU;
    if (x > RW_HALF_PI) x = RW_PI - x;
    else if (x < -RW_HALF_PI) x = -RW_PI - x;
    float x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.008333331f + x2 * (-0.000198409f + x2 * 0.0000027526f))));
}
static inline float rw_cosf(float x) { return rw_sinf(x + RW_HALF_PI); }

static inline float rw_sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t u; } v = { x };
    v.u = 0x1fbd1df5u + (v.u >> 1);
    float g = v.f;
    g = 0.5f * (g + x / g);
    g = 0.5f * (g + x / g);
    g = 0.5f * (g + x / g);
    return g;
}

static inline float rw_expf(float x) {
    if (x < -20.0f) return 0.0f;
    if (x > 20.0f) x = 20.0f;
    /* exp(x) = 2^(x / ln2) = 2^n * 2^f */
    float y = x * 1.4426950408889634f;
    int32_t n = rw_floori(y);
    float f = y - (float)n;
    /* 2^f on [0,1] via 5th-order polynomial */
    float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    union { float f; uint32_t u; } s;
    s.u = (uint32_t)(n + 127) << 23;
    return p * s.f;
}

static inline float rw_logf(float x) {
    if (x <= 1e-12f) return -27.631f;
    union { float f; uint32_t u; } v = { x };
    int32_t e = (int32_t)((v.u >> 23) & 0xFFu) - 127;
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    float m = v.f;
    /* ln(m) on [1, 2] using t = (m - 1) / (m + 1) */
    float t = (m - 1.0f) / (m + 1.0f);
    float t2 = t * t;
    float lnm = 2.0f * t * (1.0f + t2 * (0.33333333f + t2 * (0.2f + t2 * (0.14285714f + t2 * 0.11111111f))));
    return (float)e * 0.69314718f + lnm;
}

static inline float rw_powf(float base, float expv) {
    if (base <= 0.0f) return 0.0f;
    return rw_expf(expv * rw_logf(base));
}

static inline float rw_tanhf(float x) {
    if (x > 6.0f) return 1.0f;
    if (x < -6.0f) return -1.0f;
    float e2 = rw_expf(2.0f * x);
    return (e2 - 1.0f) / (e2 + 1.0f);
}

/* ---- Deterministic Water.js & SeabedV2 Fluid / Surge Field ---- */

static inline float rw_hash(uint32_t seed, uint32_t key, uint32_t idx) {
    uint32_t x = seed ^ (key * 0x9e3779b1u) ^ (idx * 0x85ebca6bu);
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    x ^= (x >> 16);
    return (float)x * (1.0f / 4294967296.0f);
}

static inline float rw_water_noise(uint32_t seed, uint32_t key, float t) {
    int32_t i = rw_floori(t);
    float f = t - (float)i;
    float s = f * f * f * (10.0f + f * (6.0f * f - 15.0f));
    float a = rw_hash(seed, key, (uint32_t)i);
    float b = rw_hash(seed, key, (uint32_t)(i + 1));
    return 2.0f * rw_mixf(a, b, s) - 1.0f;
}

static inline float rw_water_surge_side(uint32_t seed, float t, float h, int side) {
    uint32_t k = (uint32_t)(5 + side * 6);
    float tau = t - 0.93f * (float)side - h * (side ? 1.35f : 1.02f) + rw_hash(seed, k, 0u) * 7.0f;
    float phase = tau * (side ? 1.07f : 1.38f) + 1.37f * rw_water_noise(seed, k + 1u, tau * (1.0f / 3.3f));
    return (3.9f + 1.7f * rw_water_noise(seed, k + 2u, tau * (1.0f / 2.1f))) * rw_sinf(phase)
         + 3.4f * rw_water_noise(seed, k + 3u, tau * (1.0f / 1.77f))
         + 1.5f * rw_water_noise(seed, k + 4u, tau * (1.0f / 1.19f));
}

static inline float rw_water_velocity(uint32_t seed, float t, float x, float y) {
    t *= 0.88f;
    float h = (262.0f - y) * (1.0f / 237.0f);
    float across = x * (1.0f / 300.0f);
    float tide = t - 1.8f * across - 0.9f * h;
    float strength = 0.34f + 0.86f * rw_smooth(0.5f + 0.5f * rw_water_noise(seed, 1u, tide * (1.0f / 4.6f)));
    float blend = rw_smooth((across - 0.2f) * (1.0f / 0.6f));
    float eddy;
    if (blend <= 0.0f) eddy = rw_water_surge_side(seed, t, h, 0);
    else if (blend >= 1.0f) eddy = rw_water_surge_side(seed, t, h, 1);
    else eddy = rw_mixf(rw_water_surge_side(seed, t, h, 0), rw_water_surge_side(seed, t, h, 1), blend);
    return 2.8f * rw_water_noise(seed, 2u, tide * (1.0f / 3.45f)) + strength * eddy;
}

typedef struct {
    bool  active;
    int   dir;
    float frontX;
    float timeEnv;
} RwSurgeState;

typedef struct {
    float vx;
    float env;
    int   dir;
} RwSurge;

static inline RwSurgeState rw_surge_state(uint32_t seed, float tm) {
    const float shifted = tm - 1.6f;
    const int32_t cycle = rw_floori(shifted * (1.0f / 14.0f));
    const float local = shifted - (float)cycle * 14.0f;
    if (local < 0.0f || local > 5.4f) {
        return (RwSurgeState){false, 0, -999.0f, 0.0f};
    }
    const float u = local * (1.0f / 5.4f);
    int dir;
    if (cycle == 0) dir = 1;
    else if (cycle & 1) dir = -1;
    else dir = (rw_hash(seed, 811u, (uint32_t)cycle) > 0.35f) ? 1 : -1;
    float frontX = dir > 0 ? rw_mixf(-42.0f, 342.0f, u) : rw_mixf(342.0f, -42.0f, u);
    return (RwSurgeState){true, dir, frontX, rw_sinf(RW_PI * u)};
}

static inline RwSurge rw_surge_sample_state(const RwSurgeState *st, float x, float y) {
    if (!st->active) return (RwSurge){0.0f, 0.0f, 0};
    float dx = (x - st->frontX) * (1.0f / 56.0f);
    float spatial = rw_expf(-dx * dx);
    float heightFactor = 0.62f + 0.38f * rw_clampf((265.0f - y) * (1.0f / 230.0f), 0.0f, 1.0f);
    float env = st->timeEnv * spatial;
    float vx = (float)st->dir * 10.8f * env * heightFactor;
    return (RwSurge){vx, env, st->dir};
}

static inline RwSurge rw_surge_sample(uint32_t seed, float tm, float x, float y) {
    RwSurgeState st = rw_surge_state(seed, tm);
    return rw_surge_sample_state(&st, x, y);
}

/* Periodic 55.0s flowVelocity matching build_duo_a2.py patchPeriodicSeabed() */
static inline float rw_flow_velocity(uint32_t seed, float time, float x, float y) {
    float tm = rw_fmod_pos(time, 55.0f);
    float tAmb = 27.5f - 27.5f * rw_cosf(RW_TAU * tm * (1.0f / 55.0f));
    float base = rw_water_velocity(seed, tAmb, x, y);
    return base + rw_surge_sample(seed, tm, x, y).vx;
}

/* ---- 8-bit Canvas Rasterizer Primitives ---- */

typedef struct {
    uint8_t *dst;
    int      w, h, stride;
    float    sx, sy; /* W / 300.0f, H / 308.0f */
    bool     thick;  /* subtle 2px boost on focal strokes when W >= 432 */
} RwCanvas;

static inline void rw_px(const RwCanvas *c, int x, int y, uint8_t code) {
    if ((unsigned)x < (unsigned)c->w && (unsigned)y < (unsigned)c->h)
        c->dst[y * c->stride + x] = code;
}

/* Draw crisp integer Bresenham line; when wide > 1, add 1 neighbor pixel cleanly */
static void rw_line_i(const RwCanvas *c, int x0, int y0, int x1, int y1, uint8_t code, int wide) {
    int dx = x1 - x0; if (dx < 0) dx = -dx;
    int dy = y1 - y0; if (dy < 0) dy = -dy;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;
    const bool horiz = dx >= dy;
    for (;;) {
        rw_px(c, x0, y0, code);
        if (wide >= 2) {
            if (horiz) rw_px(c, x0, y0 + 1, code);
            else       rw_px(c, x0 + 1, y0, code);
        }
        if (wide >= 3) {
            if (horiz) rw_px(c, x0, y0 - 1, code);
            else       rw_px(c, x0 - 1, y0, code);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 <  dx) { err += dx; y0 += sy; }
    }
}

static inline void rw_line_f(const RwCanvas *c, float x0, float y0, float x1, float y1, uint8_t code, int wide) {
    rw_line_i(c, rw_roundi(x0 * c->sx), rw_roundi(y0 * c->sy),
                 rw_roundi(x1 * c->sx), rw_roundi(y1 * c->sy), code, wide);
}

static void rw_quad_f(const RwCanvas *c, float x0, float y0, float cx, float cy,
                      float x1, float y1, uint8_t code, int wide, int steps) {
    float px = x0, py = y0;
    float inv = 1.0f / (float)steps;
    for (int i = 1; i <= steps; i++) {
        float t = (float)i * inv, mt = 1.0f - t;
        float nx = mt * mt * x0 + 2.0f * mt * t * cx + t * t * x1;
        float ny = mt * mt * y0 + 2.0f * mt * t * cy + t * t * y1;
        rw_line_f(c, px, py, nx, ny, code, wide);
        px = nx; py = ny;
    }
}

static void rw_fill_circle_f(const RwCanvas *c, float cx, float cy, float r, uint8_t code) {
    float px = cx * c->sx, py = cy * c->sy;
    float rx = r * c->sx, ry = r * c->sy;
    if (rx < 0.4f || ry < 0.4f) {
        rw_px(c, rw_roundi(px), rw_roundi(py), code);
        return;
    }
    int y0 = rw_floori(py - ry); if (y0 < 0) y0 = 0;
    int y1 = rw_floori(py + ry + 1.0f); if (y1 >= c->h) y1 = c->h - 1;
    float inv_ry2 = 1.0f / (ry * ry + 1e-5f);
    for (int y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - py;
        float t = 1.0f - dy * dy * inv_ry2;
        if (t <= 0.0f) continue;
        float dx = rx * rw_sqrtf(t);
        int x0 = rw_floori(px - dx + 0.5f); if (x0 < 0) x0 = 0;
        int x1 = rw_floori(px + dx + 0.5f); if (x1 >= c->w) x1 = c->w - 1;
        uint8_t *row = c->dst + y * c->stride;
        for (int x = x0; x <= x1; x++) row[x] = code;
    }
}

static void rw_ellipse_arc_f(const RwCanvas *c, float cx, float cy, float rx, float ry,
                             float a0, float a1, uint8_t code, int wide, int segs) {
    if (segs < 4) segs = 4;
    float inv = (a1 - a0) / (float)segs;
    float px = cx + rx * rw_cosf(a0);
    float py = cy + ry * rw_sinf(a0);
    for (int i = 1; i <= segs; i++) {
        float a = a0 + (float)i * inv;
        float nx = cx + rx * rw_cosf(a);
        float ny = cy + ry * rw_sinf(a);
        rw_line_f(c, px, py, nx, ny, code, wide);
        px = nx; py = ny;
    }
}

/* Scanline polygon filler (even-odd) in logical coordinates -> pixel canvas */
enum { RW_POLY_MAX = 160 };

static void rw_fill_poly_f(const RwCanvas *c, const float *vx, const float *vy, int n, uint8_t code) {
    if (n < 3 || n > RW_POLY_MAX) return;
    float sx[RW_POLY_MAX], sy[RW_POLY_MAX];
    float miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < n; i++) {
        sx[i] = vx[i] * c->sx;
        sy[i] = vy[i] * c->sy;
        if (sy[i] < miny) miny = sy[i];
        if (sy[i] > maxy) maxy = sy[i];
    }
    int y0 = rw_floori(miny); if (y0 < 0) y0 = 0;
    int y1 = rw_floori(maxy); if (y1 >= c->h) y1 = c->h - 1;
    float xs[RW_POLY_MAX];
    for (int y = y0; y <= y1; y++) {
        float yf = (float)y + 0.5f;
        int cnt = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float yj = sy[j], yi = sy[i];
            if ((yi > yf) != (yj > yf)) {
                float x = sx[j] + (yf - yj) * (sx[i] - sx[j]) / (yi - yj);
                xs[cnt++] = x;
            }
        }
        /* Insertion sort small intersection list */
        for (int i = 1; i < cnt; i++) {
            float key = xs[i];
            int j = i - 1;
            while (j >= 0 && xs[j] > key) { xs[j + 1] = xs[j]; j--; }
            xs[j + 1] = key;
        }
        uint8_t *row = c->dst + y * c->stride;
        for (int i = 0; i + 1 < cnt; i += 2) {
            int xa = rw_floori(xs[i] + 0.5f);
            int xb = rw_floori(xs[i + 1] - 0.5f);
            if (xa < 0) xa = 0;
            if (xb >= c->w) xb = c->w - 1;
            for (int x = xa; x <= xb; x++) row[x] = code;
        }
    }
}

static void rw_stroke_closed_poly_f(const RwCanvas *c, const float *vx, const float *vy, int n,
                                    uint8_t code, int wide) {
    if (n < 2) return;
    for (int i = 0; i < n; i++) {
        int j = (i + 1 == n) ? 0 : i + 1;
        rw_line_f(c, vx[i], vy[i], vx[j], vy[j], code, wide);
    }
}

/* ---- SeabedV2 Geometry Constants ---- */

static inline float rw_ground(float k) { return 56.0f + 185.0f * k; }
static inline float rw_surface_y(float k) { return 22.5f + (k - 0.90f) * 10.0f; }

/* Source plane k per emitter [0..3]: leftNear, rockPlane, rockPlane, rightFar */
static const float RW_SRC_K[4] = { 1.15f, 1.09f, 1.09f, 0.82f };

/* Palette codes (1-based canvas index = slot + 1; 0 = #000 occlusion) */
enum {
    RW_C_SLATE  = 1,  /* slot 0:  #295d73 dark slate-teal */
    RW_C_PKDARK = 2,  /* slot 1:  #419d6a Plankton dark green */
    RW_C_GREEN  = 3,  /* slot 2:  #62ee9c Plankton neon green */
    RW_C_CRAB   = 4,  /* slot 3:  #39dac5 cyan-teal crab carapace */
    RW_C_DEEP   = 5,  /* slot 4:  #10506a deep teal water/far grass */
    RW_C_MID    = 6,  /* slot 5:  #108194 mid teal water/near grass/jelly dome */
    RW_C_FOAM   = 7,  /* slot 6:  #20cabd seafoam accent */
    RW_C_ROSE   = 8,  /* slot 7:  #c58594 muted rose hermit crab shell */
    RW_C_CYAN   = 9,  /* slot 8:  #62deff bioluminescent bright cyan */
    RW_C_YELLOW = 10, /* slot 9:  #ffea4a SpongeBob bright yellow */
    RW_C_ORANGE = 12, /* slot 11: #ff9d41 warm orange */
    RW_C_RED    = 14, /* slot 13: #ff5962 bright coral red */
    RW_C_MARINE = 16, /* slot 15: #4aaacd light marine blue */
};

/* 5-bit Thought & Emote Cue Codes (packed into upper 5 bits of command guest field) */
enum {
    RW_TH_NONE              = 0,
    /* Group A: Fluffy Cartoon Thought Clouds (7-puff union + curved tail dots + spring physics) */
    RW_TH_PK_DOTS           = 1,  /* Plankton: bouncing wave dots ... (thinking lead-in) */
    RW_TH_PK_BULB           = 2,  /* Plankton: glowing lightbulb + rays (scheming / idea!) */
    RW_TH_PK_FRIEND         = 3,  /* Plankton: mini SpongeBob face (thinking of / approaching SpongeBob!) */
    RW_TH_PK_EYES           = 4,  /* Plankton: curious glancing eyes (planning to roam / explore!) */
    RW_TH_PK_BUBBLE         = 5,  /* Plankton: glossy double bubbles (chasing bubble) */
    RW_TH_PK_JELLY          = 6,  /* Plankton: pulsing moon jellyfish */
    RW_TH_PK_SEAHORSE       = 7,  /* Plankton: curled mini seahorse */
    RW_TH_PK_CRAB           = 8,  /* Plankton: pink-shelled hermit crab */
    RW_TH_PK_SHRIMP         = 9,  /* Plankton: scuttling seabed shrimp */
    RW_TH_SB_DOTS           = 10, /* SpongeBob: bouncing wave dots ... (thinking lead-in) */
    RW_TH_SB_BUBBLE         = 11, /* SpongeBob: glossy double bubbles */
    RW_TH_SB_JELLY          = 12, /* SpongeBob: pulsing moon jellyfish */
    RW_TH_SB_FRIEND         = 13, /* SpongeBob: mini Plankton face (inviting / thinking of Plankton!) */
    RW_TH_BOTH_BUBBLE       = 14, /* Joint attention: both thinking of bubble */
    RW_TH_BOTH_JELLY        = 15, /* Joint attention: both watching moon jellyfish */
    /* Group B: Anatomically Grounded Frameless Comic Emotes (spring pop + fade-out) */
    RW_TH_PK_QUESTION       = 16, /* Plankton: tilted bold ? */
    RW_TH_PK_EXCLAIM        = 17, /* Plankton: dynamic ! + shock rays */
    RW_TH_PK_HEART          = 18, /* Plankton: floating twin hearts */
    RW_TH_PK_NOTE           = 19, /* Plankton: dancing musical notes */
    RW_TH_PK_SWEAT          = 20, /* Plankton: temple-anchored anime sweat drop */
    RW_TH_SB_QUESTION       = 21, /* SpongeBob: tilted bold ? */
    RW_TH_SB_EXCLAIM        = 22, /* SpongeBob: dynamic ! + shock rays */
    RW_TH_SB_HEART          = 23, /* SpongeBob: floating twin hearts */
    RW_TH_SB_NOTE           = 24, /* SpongeBob: dancing musical notes */
    RW_TH_SB_SILENT         = 25, /* SpongeBob: soft sequential ... */
    RW_TH_BOTH_FEED         = 26, /* Both: golden sparkle star + ! on food drop */
    RW_TH_PK_FEED           = 27, /* Plankton: golden sparkle star + ! on solo food drop */
    RW_TH_BOTH_HEART        = 28, /* Both: warm floating hearts on duo celebration */
    RW_TH_BOTH_EXCLAIM      = 29, /* Both: dynamic ! + shock rays on tap-glass */
    RW_TH_SB_EYES           = 30, /* SpongeBob: curious glancing eyes (strolling to sightsee) */
};

/* Group ID for seamless in-cloud morphing (cloud stays open across DOTS -> TARGET!) */
static inline uint8_t rw_thought_cloud_group(uint8_t code) {
    if (code >= RW_TH_PK_DOTS && code <= RW_TH_PK_SHRIMP) return 1u; /* Plankton cloud */
    if ((code >= RW_TH_SB_DOTS && code <= RW_TH_SB_FRIEND) || code == RW_TH_SB_EYES) return 2u; /* SB cloud */
    if (code == RW_TH_BOTH_BUBBLE || code == RW_TH_BOTH_JELLY) return 3u; /* Both clouds */
    return 0u; /* Frameless emote or none */
}

/* ---- 1.4.6 Live Two-Way World Interaction & Interactive Landmark State ---- */

enum { RW_MAX_SPORES = 6 };

typedef struct {
    float   x, y;
    float   vx, vy;
    uint8_t age, life;
    uint8_t col;
    bool    active;
} RwSpore;

typedef struct {
    /* Direction 1: Two-Way Causal Ecology */
    uint8_t  crab_state;         /* 0=normal stroll, 1=startled tuck-in shell, 2=peek & pincer wave */
    uint8_t  crab_age;
    uint16_t crab_cd;
    float    crab_x_off;         /* Holds crab stationary while tucked/waving, decays smoothly after */
    float    crab_anchor_x;
    uint8_t  shrimp_hop_age;     /* 0=normal, 1..22=startled high sand-kick tail-flick leap */
    uint16_t shrimp_cd;
    float    shrimp_x_off;       /* Dart displacement away from character */
    int8_t   shrimp_dart_dir;
    float    shrimp_launch_x;
    float    shrimp_launch_y;
    uint8_t  jelly_glow_age;     /* 0=normal, 1..38=bioluminescent cyan pulse + surge + stardust */
    uint16_t jelly_cd;
    uint8_t  seahorse_glow_age;  /* 0=normal, 1..32=joyful fin flutter + bob + snout bubble rings */
    uint16_t seahorse_cd;
    uint8_t  school_scatter_age; /* 0=normal, 1..24=fast tail-wag + schooling fan-out reflex */
    uint16_t school_cd;
    /* Direction 2: Interactive Landmarks (Pink Scallop Shell + Seagrass Bending + Coral Spores) */
    uint8_t  shell_burst_age;    /* 0=idle, 1..80=knocked pink shell -> pearl star + 6-bubble geyser */
    uint16_t shell_cd;
    float    grass_bend_l;       /* Left seagrass physical contact bend (underdamped spring) */
    float    grass_vel_l;
    float    grass_bend_r;       /* Right seagrass physical contact bend (underdamped spring) */
    float    grass_vel_r;
    uint16_t spore_cd_l;
    uint16_t spore_cd_r;
    RwSpore  spores[RW_MAX_SPORES];
} RwWorldFx;

/* ---- 1. Water Surface + Bubble Surface Lift + Tidal Surge Glint ---- */

static float rw_bubble_surface_lift(float x, float k, const Aqd6Bubble *bubs, unsigned n_bubs) {
    if (!bubs || !n_bubs) return 0.0f;
    float dy = 0.0f;
    float sy = rw_surface_y(k);
    for (unsigned i = 0; i < n_bubs; i++) {
        if (bubs[i].flags & 1u) continue;
        float bx = (float)bubs[i].x_q4 * 0.0625f;
        float dx = x - bx;
        if (rw_fabsf(dx) > 28.0f) continue;
        float by = (float)bubs[i].y_q4 * 0.0625f;
        float dist = by - sy;
        if (dist > 28.0f || dist < -14.0f) continue;
        float bellX = rw_expf(-(dx * dx) * (1.0f / 84.0f));
        if (dist >= 1.0f) {
            dy -= 2.45f * rw_smooth((28.0f - dist) * (1.0f / 27.0f)) * bellX;
        } else {
            float after = rw_clampf((1.0f - dist) * (1.0f / 15.0f), 0.0f, 1.0f);
            dy += 1.05f * rw_sinf(after * RW_PI * 1.5f) * (1.0f - after) * bellX;
        }
    }
    return rw_clampf(dy, -3.2f, 1.6f);
}

static void rw_draw_water_surface(const RwCanvas *c, float tm, uint32_t seed,
                                  const Aqd6Bubble *bubs, unsigned n_bubs) {
    const float tAmb = 27.5f - 27.5f * rw_cosf(RW_TAU * tm * (1.0f / 55.0f));
    const RwSurgeState st = rw_surge_state(seed, tm);
    const float w7 = 7.0f * RW_TAU * (1.0f / 55.0f);
    const float w8 = 8.0f * RW_TAU * (1.0f / 55.0f);
    const float w5 = 5.0f * RW_TAU * (1.0f / 55.0f);

    /* Far surface shimmer (k = 0.78) */
    static const struct { float x0, x1, y, ph; } far_b[2] = {
        {44.0f, 112.0f, 15.5f, 0.4f},
        {186.0f, 254.0f, 16.5f, 2.6f},
    };
    for (int bi = 0; bi < 2; bi++) {
        float x0 = far_b[bi].x0, x1 = far_b[bi].x1, inv = 1.0f / (x1 - x0);
        float px = 0.0f, py = 0.0f;
        bool first = true;
        for (float x = x0; x <= x1 + 0.01f; x += 3.0f) {
            float u = (x - x0) * inv;
            float env = rw_sinf(RW_PI * u);
            RwSurge sg = rw_surge_sample_state(&st, x, 16.0f);
            float drift = 0.65f * rw_water_noise(seed, 11u, tAmb * 0.25f + x * 0.015f);
            float y = far_b[bi].y + env * (1.3f * rw_sinf(x * 0.095f - tm * w7 + far_b[bi].ph) + drift - 0.9f * sg.env);
            if (!first) rw_line_f(c, px, py, x, y, RW_C_DEEP, 1);
            px = x; py = y; first = false;
        }
    }

    /* Main surface refraction bands (k = 0.90) */
    static const struct { float x0, x1, y, ph; } main_b[3] = {
        {22.0f, 96.0f, 22.5f, 0.0f},
        {110.0f, 204.0f, 21.5f, 1.7f},
        {218.0f, 278.0f, 23.0f, 3.4f},
    };
    const int main_w = c->thick ? 2 : 1;
    for (int bi = 0; bi < 3; bi++) {
        float x0 = main_b[bi].x0, x1 = main_b[bi].x1, inv = 1.0f / (x1 - x0);
        float px = 0.0f, py = 0.0f;
        bool first = true;
        for (float x = x0; x <= x1 + 0.01f; x += 2.5f) {
            float u = (x - x0) * inv;
            float env = rw_sinf(RW_PI * u);
            RwSurge sg = rw_surge_sample_state(&st, x, 22.0f);
            float surgeWave = sg.env * (1.55f * rw_sinf(x * 0.11f - (float)sg.dir * tm * 2.2f) - 0.75f);
            float lift = rw_bubble_surface_lift(x, 0.90f, bubs, n_bubs);
            float y = main_b[bi].y + env * (
                1.75f * rw_sinf(x * 0.082f + tm * w8 + main_b[bi].ph) +
                0.75f * rw_sinf(x * 0.14f - tm * w5 + main_b[bi].ph * 1.4f) +
                surgeWave
            ) + lift;
            if (!first) {
                uint8_t col = (sg.env > 0.36f) ? RW_C_MARINE : RW_C_MID;
                rw_line_f(c, px, py, x, y, col, main_w);
            }
            px = x; py = y; first = false;
        }
    }
}

/* ---- 2. Marine Snow (18 particles, exact 55s periodic bands) ---- */

static void rw_draw_marine_snow(const RwCanvas *c, float tm, uint32_t seed, float dmin, float dmax) {
    const RwSurgeState st = rw_surge_state(seed, tm);
    const float w3 = 3.0f * RW_TAU * (1.0f / 55.0f);
    const float w7 = 7.0f * RW_TAU * (1.0f / 55.0f);
    for (uint32_t i = 0; i < 18u; i++) {
        float k = rw_mixf(0.76f, 1.14f, rw_hash(seed, 701u, i));
        if (k < dmin || k >= dmax) continue;
        float x0 = rw_mixf(20.0f, 280.0f, rw_hash(seed, 702u, i));
        float y0 = rw_mixf(34.0f, 248.0f, rw_hash(seed, 703u, i));
        float ph = rw_hash(seed, 704u, i) * RW_TAU;
        float spanY = k < 0.90f ? 110.0f : (k < 1.03f ? 154.0f : 218.0f);
        float bandLo = 32.0f + (y0 - 32.0f) * (218.0f - spanY) * (1.0f / 218.0f);
        float speedY = spanY * (1.0f / 55.0f);
        float localY = rw_fmod_pos(y0 - bandLo - tm * speedY, spanY);
        float y = bandLo + localY;
        float vx = rw_flow_velocity(seed, tm, x0, y);
        RwSurge sg = rw_surge_sample_state(&st, x0, y);
        float x = 16.0f + rw_fmod_pos(x0 + vx * 3.4f + 5.5f * rw_sinf(tm * w3 + ph) - 16.0f, 268.0f);
        float twinkle = 0.28f + 0.72f * (0.5f + 0.5f * rw_sinf(tm * w7 + ph));
        float edgeFade = rw_smooth(rw_minf(localY * (1.0f / 16.0f), (spanY - localY) * (1.0f / 18.0f)));
        float alpha = rw_clampf(twinkle * edgeFade * (k < 0.95f ? 0.58f : 0.78f) * (1.0f + 0.35f * sg.env), 0.0f, 0.95f);
        if (alpha < 0.24f) continue;
        uint8_t col = (k < 0.95f) ? RW_C_DEEP : (alpha > 0.58f ? RW_C_MID : RW_C_SLATE);
        int ix = rw_roundi(x * c->sx), iy = rw_roundi(y * c->sy);
        rw_px(c, ix, iy, col);
        if (c->thick && k > 1.04f && (i % 3u) == 0u) {
            rw_px(c, ix + 1, iy, col);
            rw_px(c, ix, iy + 1, col);
        }
    }
}

/* ---- 3. Distant Fish Schools (2 schools, #000 fill + outline) ---- */

static void rw_draw_fish(const RwCanvas *c, float x, float y, float dir, float size,
                         float tailPhase, uint8_t col) {
    float wag = 1.6f * rw_sinf(tailPhase);
    /* Build 10-point polygon directly from SeabedV2 drawFish curves */
    float vx[12], vy[12];
    const float pts[12][2] = {
        {  5.6f,  0.0f },
        {  3.0f, -1.6f },
        {  0.2f, -1.9f },
        { -2.5f, -0.9f },
        { -5.8f, -2.4f + wag * 0.45f },
        { -4.9f,  0.0f + wag * 0.22f },
        { -5.8f,  2.4f + wag * 0.45f },
        { -2.5f,  0.9f },
        {  0.2f,  1.9f },
        {  3.0f,  1.6f },
    };
    const int n = 10;
    for (int i = 0; i < n; i++) {
        vx[i] = x + dir * size * pts[i][0];
        vy[i] = y + size * pts[i][1];
    }
    rw_fill_poly_f(c, vx, vy, n, 0u);
    rw_stroke_closed_poly_f(c, vx, vy, n, col, 1);
}

static void rw_draw_distant_schools(const RwCanvas *c, float tm, uint32_t seed, const RwWorldFx *fx) {
    static const struct {
        float period, active, k, yBase, size;
        int count;
        uint32_t key;
        uint8_t col;
    } schools[2] = {
        {27.5f, 13.5f, 0.78f,  76.0f, 0.95f, 4, 1u, RW_C_SLATE},
        {55.0f, 16.0f, 0.73f, 106.0f, 0.78f, 3, 2u, RW_C_DEEP},
    };
    static const float members[4][3] = {
        {  0.0f,  0.0f, 1.00f },
        {-13.0f, -7.0f, 0.88f },
        {-17.0f,  6.0f, 0.84f },
        {-29.0f, -1.0f, 0.76f },
    };
    float scat = 0.0f, wag_boost = 0.0f;
    if (fx && fx->school_scatter_age > 0u && fx->school_scatter_age <= 24u) {
        float su = (float)fx->school_scatter_age * (1.0f / 24.0f);
        scat = rw_sinf(su * RW_PI);
        wag_boost = (float)fx->school_scatter_age * 0.62f;
    }
    for (int s = 0; s < 2; s++) {
        float shifted = (s == 0) ? tm : rw_fmod_pos(tm - 13.0f, 55.0f);
        int32_t cycle = rw_floori(shifted / schools[s].period);
        float local = shifted - (float)cycle * schools[s].period;
        if (local > schools[s].active) continue;
        float u = local / schools[s].active;
        float dir = (rw_hash(seed, 300u + schools[s].key, (uint32_t)cycle) > 0.5f) ? 1.0f : -1.0f;
        float yShift = (rw_hash(seed, 310u + schools[s].key, (uint32_t)cycle) - 0.5f) * 26.0f;
        float baseX = dir > 0.0f ? rw_mixf(18.0f, 282.0f, u) : rw_mixf(282.0f, 18.0f, u);
        float baseY = schools[s].yBase + yShift;
        for (int i = 0; i < schools[s].count; i++) {
            float fan_x = dir * (4.5f - (float)i * 1.4f) * scat;
            float fan_y = ((i & 1) ? -3.4f : 3.2f) * scat - 2.0f * scat;
            float fx_p = baseX + dir * members[i][0] + fan_x + 2.2f * rw_sinf(tm * 0.9f + (float)i * 1.4f);
            float fy_p = baseY + members[i][1] + fan_y + 2.8f * rw_sinf(tm * 0.75f + (float)i * 1.9f + (float)s);
            float edgeFade = rw_smooth(rw_minf((fx_p - 12.0f) * (1.0f / 26.0f), (288.0f - fx_p) * (1.0f / 26.0f)));
            if (edgeFade <= 0.20f) continue;
            uint8_t col = (scat > 0.35f && s == 0) ? RW_C_MARINE : schools[s].col;
            rw_draw_fish(c, fx_p, fy_p, dir, schools[s].size * members[i][2] * schools[s].k,
                         tm * 6.5f + wag_boost + (float)i * 1.7f + (float)s * 2.1f, col);
        }
    }
}

/* ---- 4. Drifting Minimalist Moon Jellyfish (t = 18..37s, with Two-Way Bioluminescent Resonance!) ---- */

static void rw_draw_moon_jellyfish(const RwCanvas *c, float tm, uint32_t seed, const RwWorldFx *fx) {
    if (tm < 18.0f || tm > 37.0f) return;
    float u = (tm - 18.0f) * (1.0f / 19.0f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.14f), (1.0f - u) * (1.0f / 0.14f)));
    if (env <= 0.16f) return;
    const float k = 0.76f;
    float glow_u = 0.0f, glow_env = 0.0f;
    if (fx && fx->jelly_glow_age > 0u && fx->jelly_glow_age <= 38u) {
        glow_u = (float)fx->jelly_glow_age * (1.0f / 38.0f);
        glow_env = rw_sinf(glow_u * RW_PI);
    }
    float pulse = rw_sinf(tm * (22.0f * RW_TAU / 55.0f) + glow_env * 2.6f);
    float baseX = rw_mixf(248.0f, 52.0f, u) + 3.2f * rw_sinf(tm * (6.0f * RW_TAU / 55.0f));
    float baseY = 56.0f + 7.5f * rw_sinf(u * RW_PI * 1.6f) - 1.6f * pulse - 8.8f * glow_env;
    RwSurge sg = rw_surge_sample(seed, tm, baseX, baseY);
    float x = baseX + sg.vx * 0.9f;
    float y = baseY;
    float rx = (5.8f + 0.9f * pulse - 0.5f * glow_env) * k;
    float ry = (4.1f - 0.65f * pulse + 0.45f * glow_env) * k;
    float rot = -0.18f + 0.08f * pulse;
    float cr = rw_cosf(rot), sr = rw_sinf(rot);

    /* Expanding bioluminescent cyan aura ring when resonating with Plankton / SpongeBob! */
    if (glow_env > 0.12f && glow_u < 0.80f) {
        float arx = rx * (1.22f + 0.95f * glow_u);
        float ary = ry * (1.18f + 0.85f * glow_u);
        uint8_t acol = (glow_u < 0.45f) ? RW_C_CYAN : RW_C_MID;
        rw_ellipse_arc_f(c, x, y - 0.8f, arx, ary, RW_PI * 0.92f, RW_PI * 2.08f, acol, 1, 12);
    }

    /* Dome polygon (upper semi-ellipse + scalloped base) */
    float vx[20], vy[20];
    int n = 0;
    for (int i = 0; i <= 10; i++) {
        float a = RW_PI + (float)i * (RW_PI / 10.0f);
        float lx = rx * rw_cosf(a), ly = ry * rw_sinf(a);
        vx[n] = x + lx * cr - ly * sr;
        vy[n] = y + lx * sr + ly * cr;
        n++;
    }
    const float bot[3][2] = { {rx * 0.35f, ry * 0.22f}, {0.0f, ry * 0.10f}, {-rx * 0.35f, ry * 0.22f} };
    for (int i = 0; i < 3; i++) {
        float lx = bot[i][0], ly = bot[i][1];
        vx[n] = x + lx * cr - ly * sr;
        vy[n] = y + lx * sr + ly * cr;
        n++;
    }
    rw_fill_poly_f(c, vx, vy, n, 0u);
    uint8_t dome_col = (glow_env > 0.28f) ? RW_C_CYAN : RW_C_MID;
    rw_stroke_closed_poly_f(c, vx, vy, n, dome_col, (glow_env > 0.45f && c->thick) ? 2 : 1);

    /* Inner bioluminescent cyan/golden arc */
    float px = 0.0f, py = 0.0f;
    uint8_t core_col = (glow_env > 0.55f) ? RW_C_YELLOW : RW_C_CYAN;
    for (int i = 0; i <= 6; i++) {
        float a = RW_PI * (1.15f + 0.70f * ((float)i / 6.0f));
        float lx = rx * 0.56f * rw_cosf(a);
        float ly = -ry * 0.12f + ry * 0.52f * rw_sinf(a);
        float wx = x + lx * cr - ly * sr;
        float wy = y + lx * sr + ly * cr;
        if (i > 0) rw_line_f(c, px, py, wx, wy, core_col, 1);
        px = wx; py = wy;
    }

    /* 3 soft trailing tentacles */
    uint8_t tent_col = (glow_env > 0.32f) ? RW_C_MARINE : RW_C_DEEP;
    for (int tIdx = -1; tIdx <= 1; tIdx++) {
        float ox = (float)tIdx * rx * 0.42f;
        float len = (tIdx == 0 ? 11.5f : 8.5f) * k;
        float w1 = (1.6f + 0.4f * (float)(tIdx < 0 ? -tIdx : tIdx)) * rw_sinf(tm * (16.0f * RW_TAU / 55.0f) + (float)tIdx * 1.4f);
        float w2 = 2.2f * rw_sinf(tm * (16.0f * RW_TAU / 55.0f) + (float)tIdx * 1.4f - 1.2f);
        float p0x = ox, p0y = ry * 0.10f;
        float p1x = ox + w1, p1y = len * 0.5f;
        float p2x = ox + w2 + 1.5f, p2y = len;
        rw_quad_f(c,
                  x + p0x * cr - p0y * sr, y + p0x * sr + p0y * cr,
                  x + p1x * cr - p1y * sr, y + p1x * sr + p1y * cr,
                  x + p2x * cr - p2y * sr, y + p2x * sr + p2y * cr,
                  tent_col, 1, 5);
    }

    /* Twinkling bioluminescent stardust motes drifting down when resonating! */
    if (glow_env > 0.15f) {
        static const float m_off[5] = { -6.2f, -2.8f, 0.4f, 3.3f, 6.4f };
        for (int m = 0; m < 5; m++) {
            float drop = (4.5f + 13.0f * glow_u) + (float)(m & 1) * 2.8f;
            float mx = x + m_off[m] + 1.4f * rw_sinf(glow_u * 9.0f + (float)m * 1.7f);
            float my = y + 6.0f + drop;
            uint8_t mc = ((m + (int)(fx->jelly_glow_age >> 1)) & 1) ? RW_C_CYAN : RW_C_YELLOW;
            rw_fill_circle_f(c, mx, my, (m == 2) ? 0.95f : 0.72f, mc);
        }
    }
}

/* ---- 5. Mini Seahorse Silhouette (t = 3.0..16.5s, with Two-Way Joyful Shimmer!) ---- */

static void rw_draw_mini_seahorse(const RwCanvas *c, float tm, uint32_t seed, const RwWorldFx *fx) {
    if (tm < 3.0f || tm > 16.5f) return;
    float u = (tm - 3.0f) * (1.0f / 13.5f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.16f), (1.0f - u) * (1.0f / 0.16f)));
    if (env <= 0.16f) return;
    const float k = 0.81f;
    float sh_u = 0.0f, sh_env = 0.0f;
    if (fx && fx->seahorse_glow_age > 0u && fx->seahorse_glow_age <= 32u) {
        sh_u = (float)fx->seahorse_glow_age * (1.0f / 32.0f);
        sh_env = rw_sinf(sh_u * RW_PI);
    }
    float bob = rw_sinf(tm * (22.0f * RW_TAU / 55.0f));
    float fin = rw_sinf(tm * (66.0f * RW_TAU / 55.0f) + (sh_env > 0.05f ? sh_u * 18.0f : 0.0f));
    float baseX = rw_mixf(58.0f, 134.0f, u) + 2.4f * rw_sinf(tm * (10.0f * RW_TAU / 55.0f));
    float baseY = 142.0f - 16.0f * rw_sinf(u * RW_PI) + 3.2f * bob - 4.2f * sh_env;
    RwSurge sg = rw_surge_sample(seed, tm, baseX, baseY);
    float x = baseX + sg.vx * 0.72f;
    float y = baseY;
    float rot = 0.08f + 0.07f * bob - 0.12f * sh_env;
    float cr = rw_cosf(rot) * k, sr = rw_sinf(rot) * k;

    /* Exact curved seahorse body sampled along the 12 quadratic curves in seabed_a2.js */
    static const float body[12][4] = {
        {  2.4f, -5.9f,  1.5f, -6.9f },
        { -0.5f, -8.4f, -2.1f, -6.4f },
        { -2.6f, -4.6f, -1.6f, -2.8f },
        { -3.2f,  0.2f, -1.5f,  3.6f },
        { -0.4f,  5.8f, -1.8f,  7.6f },
        { -3.2f,  9.0f, -1.6f,  9.7f },
        { -0.1f,  9.8f,  0.1f,  8.4f },
        {  0.2f,  7.0f,  1.0f,  4.8f },
        {  3.4f,  1.8f,  1.9f, -1.4f },
        {  1.2f, -2.8f,  2.0f, -4.2f },
        {  3.4f, -4.4f,  4.6f, -5.1f },
        {  4.6f, -5.45f, 4.6f, -5.8f },
    };
    float vx[36], vy[36];
    int n = 0;
    float lx0 = 4.6f, ly0 = -5.8f;
    for (int i = 0; i < 12; i++) {
        float cx = body[i][0], cy = body[i][1], lx1 = body[i][2], ly1 = body[i][3];
        for (int s = 1; s <= 2; s++) {
            float t = (float)s * 0.5f, mt = 1.0f - t;
            float px = mt * mt * lx0 + 2.0f * mt * t * cx + t * t * lx1;
            float py = mt * mt * ly0 + 2.0f * mt * t * cy + t * t * ly1;
            vx[n] = x + px * cr - py * sr;
            vy[n] = y + px * sr + py * cr;
            n++;
        }
        lx0 = lx1; ly0 = ly1;
    }
    rw_fill_poly_f(c, vx, vy, n, 0u);
    rw_stroke_closed_poly_f(c, vx, vy, n, (sh_env > 0.30f) ? RW_C_CYAN : RW_C_MARINE, 1);

    /* Fluttering dorsal fin + crown crest + eye glint */
    float f0x = -2.2f, f0y = -0.6f;
    float f1x = -4.8f - fin * (0.9f + 0.7f * sh_env), f1y = 0.4f + fin * 0.6f;
    float f2x = -2.1f, f2y = 2.2f;
    rw_quad_f(c,
              x + f0x * cr - f0y * sr, y + f0x * sr + f0y * cr,
              x + f1x * cr - f1y * sr, y + f1x * sr + f1y * cr,
              x + f2x * cr - f2y * sr, y + f2x * sr + f2y * cr,
              RW_C_CYAN, 1, 4);
    rw_line_f(c,
              x + (-1.5f) * cr - (-7.2f) * sr, y + (-1.5f) * sr + (-7.2f) * cr,
              x + (-2.4f) * cr - (-8.7f) * sr, y + (-2.4f) * sr + (-8.7f) * cr,
              RW_C_CYAN, 1);
    float ex = x + 0.4f * cr - (-5.8f) * sr;
    float ey = y + 0.4f * sr + (-5.8f) * cr;
    rw_fill_circle_f(c, ex, ey, 0.72f * k, (sh_env > 0.40f) ? RW_C_YELLOW : RW_C_CYAN);

    /* Two tiny greeting bubble rings puffed from the seahorse's snout! */
    if (sh_env > 0.14f) {
        float sx = x + 5.2f * cr - (-5.6f) * sr;
        float sy = y + 5.2f * sr + (-5.6f) * cr;
        for (int b = 0; b < 2; b++) {
            float bu = rw_clampf(sh_u * 1.25f - (float)b * 0.22f, 0.0f, 1.0f);
            if (bu <= 0.04f || bu >= 0.96f) continue;
            float bx = sx + 2.5f + (float)b * 2.2f + 1.1f * rw_sinf(bu * 6.0f);
            float by = sy - 11.5f * bu;
            rw_ellipse_arc_f(c, bx, by, 1.1f + 0.6f * bu, 1.1f + 0.6f * bu, 0.0f, RW_TAU, RW_C_CYAN, 1, 8);
        }
    }
}

/* ---- 6. Scuttling Seabed Shrimp (t = 40..51s, with Startled Sand-Kick Tail-Flick Leap!) ---- */

static void rw_draw_seabed_shrimp(const RwCanvas *c, float tm, const RwWorldFx *fx) {
    if (tm < 40.0f || tm > 51.0f) return;
    float u = (tm - 40.0f) * (1.0f / 11.0f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.14f), (1.0f - u) * (1.0f / 0.14f)));
    if (env <= 0.16f) return;
    const float k = 0.85f;
    float pace = rw_clampf(u + 0.035f * rw_sinf(u * RW_PI * 4.0f), 0.0f, 1.0f);
    float x = rw_clampf(rw_mixf(68.0f, 224.0f, pace) + (fx ? fx->shrimp_x_off : 0.0f), 50.0f, 256.0f);
    float gy = rw_ground(k) - 2.0f + 2.2f * rw_sinf(x * 0.05f);
    float hop = rw_fabsf(rw_sinf(tm * (28.0f * RW_TAU / 55.0f))) * 1.1f;
    float leap = 0.0f;
    if (fx && fx->shrimp_hop_age > 0u && fx->shrimp_hop_age <= 22u) {
        float hu = (float)fx->shrimp_hop_age * (1.0f / 22.0f);
        leap = 14.5f * rw_sinf(hu * RW_PI);
        /* Crisp sand-kick droplets & tail-flick water arc at launch spot! */
        if (fx->shrimp_hop_age <= 11u) {
            float su = (float)fx->shrimp_hop_age * (1.0f / 11.0f);
            float lx = fx->shrimp_launch_x, ly = fx->shrimp_launch_y;
            float ddir = (fx->shrimp_dart_dir >= 0) ? 1.0f : -1.0f;
            rw_fill_circle_f(c, lx - ddir * (3.0f + 7.5f * su), ly - 4.5f * rw_sinf(su * RW_PI), 0.85f, RW_C_MARINE);
            rw_fill_circle_f(c, lx - ddir * (1.5f + 5.0f * su), ly - 7.2f * rw_sinf(su * RW_PI), 0.75f, RW_C_CYAN);
            rw_fill_circle_f(c, lx + ddir * (2.0f + 4.0f * su), ly - 3.2f * rw_sinf(su * RW_PI), 0.70f, RW_C_SLATE);
        }
    }
    float y = gy - hop - leap;

    static const float sh[3][4] = {
        { -1.6f, -3.1f,  4.8f, -1.4f },
        {  6.4f, -0.4f,  5.0f,  0.7f },
        { -0.5f,  0.2f, -6.2f,  0.9f },
    };
    float vx[12], vy[12];
    int n = 0;
    float lx0 = -6.2f, ly0 = 0.9f;
    for (int i = 0; i < 3; i++) {
        float cx = sh[i][0], cy = sh[i][1], lx1 = sh[i][2], ly1 = sh[i][3];
        for (int s = 1; s <= 3; s++) {
            float t = (float)s * (1.0f / 3.0f), mt = 1.0f - t;
            vx[n] = x + k * (mt * mt * lx0 + 2.0f * mt * t * cx + t * t * lx1);
            vy[n] = y + k * (mt * mt * ly0 + 2.0f * mt * t * cy + t * t * ly1);
            n++;
        }
        lx0 = lx1; ly0 = ly1;
    }
    rw_fill_poly_f(c, vx, vy, n, 0u);
    rw_stroke_closed_poly_f(c, vx, vy, n, (leap > 2.5f) ? RW_C_CYAN : RW_C_MARINE, 1);

    /* Eye glint */
    rw_fill_circle_f(c, x + k * 4.0f, y + k * (-0.8f), 0.75f * k, (leap > 4.0f) ? RW_C_YELLOW : RW_C_CYAN);
    /* Tail fan + 2 sweeping antennae + 3 scuttling legs */
    rw_line_f(c, x + k * (-6.0f), y + k * 0.8f, x + k * (-8.4f), y + k * (-0.6f), RW_C_MID, 1);
    rw_line_f(c, x + k * (-6.0f), y + k * 0.8f, x + k * (-8.2f), y + k * 1.8f,    RW_C_MID, 1);
    float ant = 1.4f * rw_sinf(tm * (22.0f * RW_TAU / 55.0f)) - leap * 0.14f;
    rw_quad_f(c, x + k * 5.2f, y + k * (-0.9f), x + k * 8.2f, y + k * (-3.6f + ant),
                 x + k * 10.2f, y + k * (-5.2f + ant), RW_C_MID, 1, 4);
    rw_quad_f(c, x + k * 5.2f, y + k * (-0.4f), x + k * 7.8f, y + k * (-1.8f - ant * 0.6f),
                 x + k * 9.6f, y + k * (-2.5f - ant * 0.6f), RW_C_MID, 1, 4);
    float leg_spd = (leap > 1.0f) ? (96.0f * RW_TAU / 55.0f) : (36.0f * RW_TAU / 55.0f);
    float leg = rw_sinf(tm * leg_spd);
    rw_line_f(c, x + k * (-1.8f), y + k * 0.5f, x + k * (-2.5f + leg * 0.9f), y + k * 3.0f, RW_C_MID, 1);
    rw_line_f(c, x + k * ( 0.9f), y + k * 0.4f, x + k * ( 0.4f - leg * 0.9f), y + k * 2.9f, RW_C_MID, 1);
    rw_line_f(c, x + k * ( 3.2f), y + k * 0.3f, x + k * ( 3.2f + leg * 0.9f), y + k * 2.8f, RW_C_MID, 1);
}

/* ---- 7. Pink-Shelled Hermit Crab (t = 12.0..22.5s, with Startled Shell-Tuck & Friendly Claw-Wave!) ---- */

static void rw_draw_hermit_crab(const RwCanvas *c, float tm, const RwWorldFx *fx) {
    if (tm < 12.0f || tm > 22.5f) return;
    float u = (tm - 12.0f) * (1.0f / 10.5f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.13f), (1.0f - u) * (1.0f / 0.13f)));
    if (env <= 0.16f) return;
    const float k = 0.95f;
    float pace = rw_clampf(u + 0.048f * rw_sinf(u * RW_PI * 6.0f), 0.0f, 1.0f);
    float x = rw_clampf(rw_mixf(248.0f, 176.0f, pace) + (fx ? fx->crab_x_off : 0.0f), 160.0f, 258.0f);
    float gait = rw_clampf((1.0f + 0.905f * rw_cosf(u * RW_PI * 6.0f)) * (1.0f / 1.905f), 0.0f, 1.0f);
    float ridgeArch = -3.8f * rw_sinf(RW_PI * rw_clampf((x - 174.0f) * (1.0f / 84.0f), 0.0f, 1.0f));
    float gy = rw_ground(k) + ridgeArch - 1.2f;

    uint8_t cstate = fx ? fx->crab_state : 0u;
    uint8_t cage   = fx ? fx->crab_age   : 0u;
    float body_vis = 1.0f;
    float eye_vis  = 1.0f;
    float wave_bob = 0.0f;
    float shell_drop = 0.0f;
    if (cstate == 1u) {
        /* Startled tuck into rose shell! */
        float tu = rw_clampf((float)cage * (1.0f / 5.0f), 0.0f, 1.0f);
        body_vis = 1.0f - tu;
        eye_vis  = 1.0f - tu;
        shell_drop = 1.3f * tu - ((cage <= 6u) ? 1.8f * rw_sinf((float)cage * (RW_PI / 6.0f)) : 0.0f);
    } else if (cstate == 2u) {
        /* Cautious eye-stalk periscope first (age 1..10), then body + friendly high claw wave (age 11..34)! */
        eye_vis  = rw_clampf((float)cage * (1.0f / 8.0f), 0.0f, 1.0f);
        body_vis = rw_clampf(((float)cage - 8.0f) * (1.0f / 6.0f), 0.0f, 1.0f);
        shell_drop = 1.3f * (1.0f - body_vis);
        if (cage > 10u) {
            wave_bob = -2.4f - 1.35f * rw_sinf((float)(cage - 10u) * 0.68f);
        }
    }

    float eff_gait = (cstate == 0u) ? gait : 0.0f;
    float bob = 0.65f * eff_gait * rw_fabsf(rw_sinf(tm * (22.0f * RW_TAU / 55.0f)));
    float step = (0.18f + 0.82f * eff_gait) * rw_sinf(tm * (44.0f * RW_TAU / 55.0f));
    float peek = (cstate == 2u) ? (1.15f * eye_vis) : ((1.0f - eff_gait) * 0.72f * eye_vis);
    float y = gy - bob + shell_drop;

    /* 1) 3 articulated legs + miniature front pincer (retract cleanly inside shell when startled!) */
    if (body_vis > 0.25f) {
        float sc = body_vis;
        rw_line_f(c, x + k * (-4.8f * sc), y + k * 0.4f, x + k * ((-6.9f + step * 0.85f) * sc), y + k * (1.6f * sc), RW_C_MARINE, 1);
        rw_line_f(c, x + k * ((-6.9f + step * 0.85f) * sc), y + k * (1.6f * sc),
                     x + k * ((-7.8f + step * 1.15f) * sc), y + k * ((3.5f - rw_maxf(0.0f, step) * 0.45f) * sc), RW_C_MARINE, 1);
        rw_line_f(c, x + k * (-2.8f * sc), y + k * 0.6f, x + k * ((-4.0f - step * 0.85f) * sc), y + k * (1.9f * sc), RW_C_MARINE, 1);
        rw_line_f(c, x + k * ((-4.0f - step * 0.85f) * sc), y + k * (1.9f * sc),
                     x + k * ((-4.6f - step * 1.10f) * sc), y + k * ((3.6f - rw_maxf(0.0f, -step) * 0.45f) * sc), RW_C_MARINE, 1);
        rw_line_f(c, x + k * (-0.6f * sc), y + k * 0.7f, x + k * ((-1.2f + step * 0.75f) * sc), y + k * (2.0f * sc), RW_C_MARINE, 1);
        rw_line_f(c, x + k * ((-1.2f + step * 0.75f) * sc), y + k * (2.0f * sc),
                     x + k * ((-1.4f + step * 0.95f) * sc), y + k * ((3.6f - rw_maxf(0.0f, step) * 0.35f) * sc), RW_C_MARINE, 1);
        float clawBob = (cstate == 2u && cage > 10u)
                      ? wave_bob
                      : (0.35f * rw_sinf(tm * (22.0f * RW_TAU / 55.0f)) - peek * 0.25f);
        uint8_t claw_col = (cstate == 2u && cage > 10u) ? RW_C_CYAN : RW_C_MARINE;
        rw_quad_f(c, x + k * (-5.2f * sc), y + k * (-0.3f), x + k * (-7.4f * sc), y + k * (-0.1f + clawBob),
                     x + k * (-8.8f * sc), y + k * (-1.3f + clawBob), claw_col, 1, 3);
        rw_line_f(c, x + k * (-7.2f * sc), y + k * clawBob, x + k * (-8.6f * sc), y + k * (0.7f + clawBob), claw_col, 1);
    }

    /* 2) Cyan-teal carapace & periscoping eye-stalks */
    if (body_vis > 0.25f) {
        float sc = body_vis;
        float cvx[5] = { x + k*(-5.3f*sc), x + k*(-5.0f*sc), x + k*(-2.6f*sc), x + k*(-1.2f*sc), x + k*(-3.3f*sc) };
        float cvy[5] = { y + k*( 0.5f),    y + k*(-1.2f*sc), y + k*(-1.9f*sc), y + k*( 0.5f),    y + k*( 0.5f) };
        rw_fill_poly_f(c, cvx, cvy, 5, 0u);
        rw_stroke_closed_poly_f(c, cvx, cvy, 5, RW_C_CRAB, 1);
    }
    if (eye_vis > 0.15f) {
        float es = eye_vis;
        rw_line_f(c, x + k * (-4.8f * es), y + k * (-1.0f * es), x + k * (-6.7f * es), y + k * ((-3.5f - peek) * es), RW_C_CRAB, 1);
        rw_line_f(c, x + k * (-3.0f * es), y + k * (-1.4f * es), x + k * (-3.7f * es), y + k * ((-4.3f - peek * 0.85f) * es), RW_C_CRAB, 1);
        rw_fill_circle_f(c, x + k * (-6.8f * es), y + k * ((-3.7f - peek) * es), 0.74f * k, RW_C_CYAN);
        rw_fill_circle_f(c, x + k * (-3.7f * es), y + k * ((-4.5f - peek * 0.85f) * es), 0.74f * k, RW_C_CYAN);
    }

    /* 3) Muted-rose conical spiral shell (slot 7) + 2 internal whorl sutures */
    static const float shell_q[6][4] = {
        { -0.4f, -6.9f,  3.6f, -6.2f },
        {  6.6f, -5.6f,  8.2f, -4.8f },
        {  6.8f, -1.8f,  4.4f, -0.3f },
        {  1.2f,  1.3f, -1.8f,  0.7f },
        { -2.9f, -0.3f, -2.4f, -2.0f },
        { -2.4f, -2.0f, -2.4f, -2.0f },
    };
    float svx[18], svy[18];
    int sn = 0;
    float lx0 = -2.4f, ly0 = -2.0f;
    for (int i = 0; i < 5; i++) {
        float cx = shell_q[i][0], cy = shell_q[i][1], lx1 = shell_q[i][2], ly1 = shell_q[i][3];
        for (int s = 1; s <= 3; s++) {
            float t = (float)s * (1.0f / 3.0f), mt = 1.0f - t;
            svx[sn] = x + k * (mt * mt * lx0 + 2.0f * mt * t * cx + t * t * lx1);
            svy[sn] = y + k * (mt * mt * ly0 + 2.0f * mt * t * cy + t * t * ly1);
            sn++;
        }
        lx0 = lx1; ly0 = ly1;
    }
    rw_fill_poly_f(c, svx, svy, sn, 0u);
    rw_stroke_closed_poly_f(c, svx, svy, sn, RW_C_ROSE, c->thick ? 2 : 1);
    rw_quad_f(c, x + k * 1.2f, y + k * (-5.8f), x + k * 3.2f, y + k * (-3.2f),
                 x + k * 1.4f, y + k * 0.3f, RW_C_ROSE, 1, 4);
    rw_quad_f(c, x + k * 4.7f, y + k * (-5.4f), x + k * 5.6f, y + k * (-3.6f),
                 x + k * 4.6f, y + k * (-1.3f), RW_C_ROSE, 1, 3);

    /* Cute miniature shock spark right above the rose shell when first startled! */
    if (cstate == 1u && cage >= 1u && cage <= 10u) {
        float sy = y - k * 8.6f - (float)cage * 0.25f;
        rw_line_f(c, x - 2.2f, sy, x - 3.8f, sy - 2.8f, RW_C_YELLOW, 1);
        rw_line_f(c, x + 1.2f, sy - 0.4f, x + 2.6f, sy - 3.3f, RW_C_CYAN, 1);
    }
}

/* ---- 8. Seagrass Ribbons & A3 Feather Stems ---- */

typedef struct {
    float   base, reach, length, w;
    int     n;
    float   gain, travel, delay, restAmp, restFreq;
    uint8_t ink, vein;
    bool    slender;
} RwBladeCfg;

static void rw_blade_load(float curve[7], float anchorX, float anchorY, uint32_t seed,
                          uint32_t key, float tm, float reach, float length, float travel, float delay) {
    float lag = travel * (1.0f + 0.12f * rw_water_noise(seed, 90u + key, 0.0f));
    for (int j = 0; j <= 6; j++) {
        float u = (float)j * (1.0f / 6.0f);
        float t = tm - u * lag;
        float dt = delay * (0.65f + 0.65f * u);
        float px = anchorX + reach, py = anchorY - length * u;
        float v0 = rw_flow_velocity(seed, t,              px, py);
        float v1 = rw_flow_velocity(seed, t - dt,         px, py);
        float v2 = rw_flow_velocity(seed, t - 2.0f * dt,  px, py);
        float v3 = rw_flow_velocity(seed, t - 3.0f * dt,  px, py);
        float v5 = rw_flow_velocity(seed, t - 5.0f * dt,  px, py);
        curve[j] = 0.14f * v0 + 0.36f * v1 + 0.42f * v2 + 0.22f * v3 - 0.14f * v5;
    }
}

static inline float rw_catmull(const float curve[7], float u) {
    int n = rw_floori(6.0f * u);
    if (n > 5) n = 5;
    if (n < 0) n = 0;
    float a = u * 6.0f - (float)n;
    float p = curve[n > 0 ? n - 1 : 0];
    float q = curve[n];
    float r = curve[n + 1];
    float s = curve[n + 2 <= 6 ? n + 2 : 6];
    return q + 0.5f * a * (r - p + a * (2.0f * p - 5.0f * q + 4.0f * r - s + a * (3.0f * (q - r) + s - p)));
}

static void rw_eval_ribbon(float px[24], float py[24], const RwBladeCfg *b,
                           float anchorX, float anchorY, float tm, uint32_t seed, uint32_t key,
                           float contact_bend) {
    float curve[7];
    rw_blade_load(curve, anchorX, anchorY, seed, key, tm, b->reach, b->length, b->travel, b->delay);
    int n = b->n;
    float step = b->length / (float)n;
    float x = b->base, y = 0.0f;
    px[0] = x; py[0] = y;
    float lim = rw_maxf(9.0f, b->length * 0.32f);
    for (int i = 1; i <= n; i++) {
        float u = (float)i / (float)n;
        float arch = 1.0f - rw_powf(1.0f - u, 2.6f);
        float tipCurl = rw_maxf(0.0f, (u - 0.72f) * (1.0f / 0.28f));
        float rest = b->restAmp * rw_sinf(RW_PI * u * b->restFreq)
                   + (b->reach < 0.0f ? -4.5f : 4.5f) * tipCurl * tipCurl;
        float flex = b->gain * (0.68f * u + 0.32f * u * u) * rw_catmull(curve, u)
                   + contact_bend * (0.45f * u + 0.55f * u * u);
        float target = rw_mixf(b->base, b->reach, arch) + lim * rw_tanhf((flex + rest) / lim);
        float dx = rw_clampf(target - x, -step * 0.88f, step * 0.88f);
        x += dx;
        y -= rw_sqrtf(rw_maxf(0.01f, step * step - dx * dx));
        px[i] = x; py[i] = y;
    }
}

static void rw_draw_open_spline(const RwCanvas *c, const float *px, const float *py, int n,
                                float cx, float gy, float k, uint8_t col, int wide) {
    if (n < 2) return;
    float x0 = cx + k * px[0], y0 = gy + k * py[0];
    for (int i = 1; i < n - 1; i++) {
        float mx = cx + k * 0.5f * (px[i] + px[i + 1]);
        float my = gy + k * 0.5f * (py[i] + py[i + 1]);
        rw_quad_f(c, x0, y0, cx + k * px[i], gy + k * py[i], mx, my, col, wide, 2);
        x0 = mx; y0 = my;
    }
    rw_line_f(c, x0, y0, cx + k * px[n - 1], gy + k * py[n - 1], col, wide);
}

static void rw_draw_grass_clump(const RwCanvas *c, float planeX, float k,
                                const RwBladeCfg *blades, int n_blades,
                                float tm, uint32_t seed, uint32_t keyOff, bool fg_occ,
                                float contact_bend) {
    float gy = rw_ground(k);
    float px[24], py[24];
    float polyX[56], polyY[56];
    const int outline_w = (fg_occ && c->thick) ? 2 : 1;
    for (int bi = 0; bi < n_blades; bi++) {
        const RwBladeCfg *b = &blades[bi];
        rw_eval_ribbon(px, py, b, planeX, gy, tm, seed, keyOff + (uint32_t)bi, contact_bend);
        int n = b->n;
        if (b->slender) {
            if (fg_occ) rw_draw_open_spline(c, px, py, n + 1, planeX, gy, k, 0u, 3);
            rw_draw_open_spline(c, px, py, n + 1, planeX, gy, k, b->ink, outline_w);
            continue;
        }
        /* Build ribbon polygon: leftEdge[0..n], tip, rightEdge[n..0] */
        float lx[24], ly[24], rx[24], ry[24];
        for (int i = 0; i <= n; i++) {
            float u = (float)i / (float)n;
            int ia = i > 0 ? i - 1 : 0;
            int ib = i < n ? i + 1 : n;
            float dx = px[ib] - px[ia], dy = py[ib] - py[ia];
            float mag = rw_sqrtf(dx * dx + dy * dy);
            if (mag < 1e-4f) mag = 1.0f;
            float swell = 0.28f + 0.72f * rw_minf(1.0f, u * 3.2f);
            float tpart = rw_maxf(0.0f, (u - 0.55f) * (1.0f / 0.45f));
            float taper = 1.0f - 0.86f * rw_powf(tpart, 1.45f);
            float r = b->w * swell * taper * (0.94f + 0.08f * rw_sinf(u * 9.0f + (float)(keyOff + (uint32_t)bi)));
            float nx = dy * r / mag, ny = -dx * r / mag;
            lx[i] = planeX + k * (px[i] + nx);
            ly[i] = gy + k * (py[i] + ny);
            rx[i] = planeX + k * (px[i] - nx);
            ry[i] = gy + k * (py[i] - ny);
        }
        int pn = 0;
        for (int i = 0; i <= n; i++) { polyX[pn] = lx[i]; polyY[pn] = ly[i]; pn++; }
        polyX[pn] = planeX + k * px[n]; polyY[pn] = gy + k * py[n]; pn++;
        for (int i = n; i >= 0; i--) { polyX[pn] = rx[i]; polyY[pn] = ry[i]; pn++; }
        /* Opaque #000 interior occlusion (and subtle outer halo for foreground blades over actors!) */
        rw_fill_poly_f(c, polyX, polyY, pn, 0u);
        if (fg_occ) rw_stroke_closed_poly_f(c, polyX, polyY, pn, 0u, 3);
        rw_stroke_closed_poly_f(c, polyX, polyY, pn, b->ink, outline_w);
        if (b->vein && n > 8) {
            int s0 = (n + 1) / 4, s1 = ((n + 1) * 68) / 100;
            rw_draw_open_spline(c, px + s0, py + s0, s1 - s0, planeX, gy, k, b->vein, 1);
        }
    }
    /* Root tie line */
    rw_quad_f(c, planeX + k * (-12.0f), gy + k * 1.5f,
                 planeX + k * (-2.0f),  gy + k * (-0.5f),
                 planeX + k * 9.0f,     gy + k * 1.5f,
                 blades[n_blades - 1].ink, 1, 4);
}

static void rw_draw_feather_stem(const RwCanvas *c, float tm, uint32_t seed, float contact_bend) {
    const float planeX = 56.0f, k = 0.80f, gy = rw_ground(k);
    static const RwBladeCfg stems[2] = {
        { -4.0f, -11.0f, 82.0f, 1.4f, 14, 1.9f, 1.8f, 0.36f, 3.2f, 1.8f, RW_C_DEEP, 0, true },
        {  5.0f,  10.0f, 62.0f, 1.4f, 11, 1.6f, 1.8f, 0.36f, 3.2f, 1.8f, RW_C_DEEP, 0, true },
    };
    float px[24], py[24];
    for (int idx = 0; idx < 2; idx++) {
        rw_eval_ribbon(px, py, &stems[idx], planeX, gy, tm, seed, 40u + (uint32_t)idx, contact_bend * 0.72f);
        int n = stems[idx].n;
        rw_draw_open_spline(c, px, py, n + 1, planeX, gy, k, stems[idx].ink, 1);
        for (int i = 2; i < n; i++) {
            float u = (float)i / (float)n;
            float dx = px[i] - px[i - 1], dy = py[i] - py[i - 1];
            float mag = rw_sqrtf(dx * dx + dy * dy);
            if (mag < 1e-4f) mag = 1.0f;
            float nx = -dy / mag, ny = dx / mag;
            float tx = dx / mag, ty = dy / mag;
            float len = (5.8f - 2.6f * u) * (0.85f + 0.25f * rw_sinf((float)i * 1.7f));
            for (int side = -1; side <= 1; side += 2) {
                float ex = px[i] + ((float)side * nx * 0.92f + tx * 0.42f) * len;
                float ey = py[i] + ((float)side * ny * 0.92f + ty * 0.42f) * len;
                float mx = 0.5f * (px[i] + ex) + tx * 1.4f;
                float my = 0.5f * (py[i] + ey) + ty * 1.4f;
                rw_quad_f(c, planeX + k * px[i], gy + k * py[i],
                             planeX + k * mx,    gy + k * my,
                             planeX + k * ex,    gy + k * ey,
                             RW_C_SLATE, 1, 2);
            }
        }
    }
}

/* ---- 9. Bubbles (Precomputed Exact Trajectories) & Shell Bubbles & Surface Ripples ---- */

static void rw_draw_bubble(const RwCanvas *c, const Aqd6Bubble *b) {
    if (!b->scale_q8) return;
    float x = (float)b->x_q4 * 0.0625f;
    float y = (float)b->y_q4 * 0.0625f;
    float r = (float)b->r_q4 * 0.0625f;
    float sc = (float)b->scale_q8 * (1.0f / 255.0f);
    float k = RW_SRC_K[b->source & 3u];
    if (b->flags & 1u) {
        if (sc < 0.22f) return;
        uint8_t col = k < 0.95f ? RW_C_SLATE : RW_C_MARINE;
        float mr = rw_maxf(1.0f, r * 0.78f);
        rw_ellipse_arc_f(c, x, y, mr, mr, 0.0f, RW_TAU, col, 1, 8);
        return;
    }
    uint8_t col = k < 0.90f ? RW_C_MID : (k < 1.09f ? RW_C_MARINE : RW_C_CYAN);
    float size = rw_maxf(1.65f * k, r * 0.84f) * sc;
    if (size < 0.8f) return;
    /* Clear behind bubble for true glass-bead foreground depth */
    rw_fill_circle_f(c, x, y, size + 0.8f * k, 0u);
    int segs = size >= 4.0f ? 18 : 12;
    int bw = (c->thick && k >= 1.09f) ? 2 : 1;
    rw_ellipse_arc_f(c, x, y, size, size, 0.0f, RW_TAU, col, bw, segs);
    if (size >= 3.6f * sc && size >= 3.2f) {
        rw_ellipse_arc_f(c, x, y, size * 0.56f, size * 0.56f,
                         1.10f * RW_PI, 1.42f * RW_PI, col, 1, 5);
    }
}

static void rw_draw_air_plane(const RwCanvas *c, const Aqd6Bubble *bubs, unsigned n_bubs, int plane_id) {
    /* plane_id: 0=leftNear(src 0), 1=rockPlane(src 1,2), 2=rightFar(src 3) */
    for (unsigned i = 0; i < n_bubs; i++) {
        uint8_t s = bubs[i].source & 3u;
        bool match = (plane_id == 0 && s == 0u) ||
                     (plane_id == 1 && (s == 1u || s == 2u)) ||
                     (plane_id == 2 && s == 3u);
        if (match) rw_draw_bubble(c, &bubs[i]);
    }
}

static void rw_draw_shell_bubbles(const RwCanvas *c, float tm, uint32_t seed, const RwWorldFx *fx) {
    static const float bursts[2] = { 35.5f, 50.4f };
    const float k = 1.15f;
    const float sx0 = 83.0f + 3.0f * k;
    const float sy0 = rw_ground(k) - 10.5f * k;
    for (int bi = 0; bi < 2; bi++) {
        float local = tm - bursts[bi];
        if (local < 0.0f || local > 3.8f) continue;
        for (int m = 0; m < 2; m++) {
            float age = local - (float)m * 0.48f;
            float life = 3.8f - (float)m * 0.58f;
            if (age <= 0.0f || age >= life) continue;
            float u = age / life;
            float env = rw_smooth(rw_minf(u * (1.0f / 0.16f), (1.0f - u) * (1.0f / 0.22f)));
            if (env <= 0.20f) continue;
            float rise = 44.0f * (u * (0.85f + 0.15f * u));
            RwSurge sg = rw_surge_sample(seed, tm, 83.0f, sy0 - rise);
            float bx = sx0 + (m == 0 ? -1.4f : 2.6f) + 2.2f * rw_sinf(u * RW_PI * 2.5f + (float)m * 1.9f) + sg.vx * 0.55f;
            float by = sy0 - rise;
            float r = (m == 0 ? 2.05f : 1.38f) * k * (0.82f + 0.24f * u);
            rw_ellipse_arc_f(c, bx, by, r, r, 0.0f, RW_TAU, m == 0 ? RW_C_CYAN : RW_C_MARINE, 1, 10);
        }
    }

    /* 1.4.6 Interactive Awakened Pink Scallop Shell: Pearl Star Glint + 6-Bubble Geyser Fountain! */
    if (fx && fx->shell_burst_age > 0u && fx->shell_burst_age <= 80u) {
        unsigned ba = fx->shell_burst_age;
        if (ba >= 2u && ba <= 46u) {
            float pu = (float)(ba - 2u) * (1.0f / 44.0f);
            float psc = rw_sinf(pu * RW_PI);
            float px = sx0 - 1.2f, py = sy0 + 0.6f;
            float arm = 2.0f + 2.4f * psc * (0.65f + 0.35f * rw_sinf((float)ba * 0.7f));
            rw_line_f(c, px - arm, py, px + arm, py, RW_C_CYAN, 1);
            rw_line_f(c, px, py - arm, px, py + arm, RW_C_CYAN, 1);
            rw_fill_circle_f(c, px, py, 1.15f * psc + 0.35f, RW_C_YELLOW);
        }
        for (int m = 0; m < 6; m++) {
            int start = 2 + m * 5;
            if ((int)ba <= start) continue;
            float age = (float)((int)ba - start);
            const float life = 50.0f;
            if (age >= life) continue;
            float u = age * (1.0f / life);
            float rise = 231.0f * (u * (0.78f + 0.22f * u));
            float by = sy0 - rise;
            RwSurge sg = rw_surge_sample(seed, tm, 84.0f, by);
            float sway = (2.2f + (float)(m % 3) * 0.9f) * rw_sinf(u * RW_PI * 3.2f + (float)m * 1.45f);
            float bx = sx0 + ((m & 1) ? 1.8f : -1.6f) + sway + sg.vx * 0.55f;
            if (by > 23.5f) {
                float r = (1.45f + 0.22f * (float)(2 - (m % 3))) * (0.85f + 0.45f * u);
                uint8_t col = ((m & 1) == 0) ? RW_C_CYAN : RW_C_FOAM;
                rw_fill_circle_f(c, bx, by, r + 0.55f, 0u);
                rw_ellipse_arc_f(c, bx, by, r, r, 0.0f, RW_TAU, col, 1, 10);
            }
            /* Spawn crisp concentric water-surface ripple as each geyser bubble reaches the top! */
            if (by < 40.0f && by > 12.0f) {
                float ru = rw_clampf((40.0f - by) * (1.0f / 26.0f), 0.0f, 1.0f);
                if (rw_sinf(ru * RW_PI) > 0.20f) {
                    rw_ellipse_arc_f(c, bx, 22.8f, 4.0f + 12.0f * ru, 1.0f + 2.4f * ru,
                                     0.0f, RW_TAU, RW_C_CYAN, 1, 14);
                }
            }
        }
    }
}

static void rw_draw_spores(const RwCanvas *c, const RwWorldFx *fx) {
    if (!fx) return;
    for (int i = 0; i < RW_MAX_SPORES; i++) {
        const RwSpore *sp = &fx->spores[i];
        if (!sp->active || sp->age >= sp->life) continue;
        float u = (float)sp->age / (float)sp->life;
        float fade = rw_sinf(u * RW_PI);
        if (fade < 0.16f) continue;
        float tw = 0.5f + 0.5f * rw_sinf((float)sp->age * 0.55f + (float)i * 1.7f);
        rw_fill_circle_f(c, sp->x, sp->y, 0.78f + 0.42f * fade * tw, sp->col);
        if (tw > 0.62f && fade > 0.45f) {
            float arm = 1.8f + 0.9f * tw;
            rw_line_f(c, sp->x - arm, sp->y, sp->x + arm, sp->y, RW_C_CYAN, 1);
            rw_line_f(c, sp->x, sp->y - arm, sp->x, sp->y + arm, RW_C_CYAN, 1);
        }
    }
}

static void rw_draw_surface_ripples(const RwCanvas *c, const Aqd6Bubble *bubs, unsigned n_bubs) {
    if (!bubs || !n_bubs) return;
    for (unsigned i = 0; i < n_bubs; i++) {
        if (bubs[i].flags & 1u) continue;
        float k = RW_SRC_K[bubs[i].source & 3u];
        float sy = rw_surface_y(k);
        float px = (float)bubs[i].x_q4 * 0.0625f;
        float py = (float)bubs[i].y_q4 * 0.0625f;
        float dist = py - sy;
        if (dist > 26.0f || dist < -16.0f) continue;
        float u = rw_clampf(1.0f - (dist + 6.0f) * (1.0f / 32.0f), 0.0f, 1.0f);
        if (u <= 0.05f) continue;
        float fade = rw_sinf(RW_PI * u);
        if (fade <= 0.22f) continue;
        float rx = (4.5f + 14.0f * u) * k;
        float ry = (1.2f + 2.8f * u) * k;
        uint8_t col = k < 0.95f ? RW_C_MID : RW_C_MARINE;
        rw_ellipse_arc_f(c, px, sy, rx, ry, 0.0f, RW_TAU, col, 1, 16);
        if ((bubs[i].flags & 2u) && u > 0.20f) {
            float u2 = rw_clampf((u - 0.20f) * (1.0f / 0.80f), 0.0f, 1.0f);
            if (rw_sinf(RW_PI * u2) > 0.26f) {
                rw_ellipse_arc_f(c, px, sy, (3.2f + 9.5f * u2) * k, (0.85f + 1.9f * u2) * k,
                                 0.0f, RW_TAU, RW_C_DEEP, 1, 14);
            }
        }
    }
}

/* ---- Blade Definitions (exact seabed_a2.js parameters) ---- */

static const RwBladeCfg RW_FAR_LEFT[3] = {
    { -6.0f, -18.0f,  66.0f, 3.0f, 13, 1.65f, 1.50f, 0.30f, -3.2f, 1.8f, RW_C_DEEP,  0,         false },
    {  0.0f,  -9.0f, 112.0f, 3.9f, 20, 2.55f, 2.10f, 0.44f, -4.4f, 2.4f, RW_C_SLATE, RW_C_DEEP, false },
    {  6.0f,   8.0f,  48.0f, 2.6f, 10, 1.30f, 1.10f, 0.24f,  2.4f, 1.5f, RW_C_DEEP,  0,         false },
};
static const RwBladeCfg RW_FAR_RIGHT[2] = {
    {  6.0f,  15.0f,  76.0f, 3.2f, 15, 2.00f, 1.75f, 0.34f,  3.6f, 2.0f, RW_C_DEEP,  0, false },
    { -3.0f,  -7.0f,  50.0f, 2.6f, 11, 1.45f, 1.25f, 0.26f, -2.5f, 1.6f, RW_C_SLATE, 0, false },
};
static const RwBladeCfg RW_NEAR_LEFT[3] = {
    { -7.0f, -14.0f,  34.0f, 2.6f,  9, 1.28f, 0.95f, 0.22f, -2.6f, 1.4f, RW_C_MID, 0, false },
    {  1.0f,  -3.0f,  25.0f, 2.3f,  8, 1.05f, 0.78f, 0.18f, -1.8f, 1.3f, RW_C_MID, 0, false },
    {  7.0f,   6.0f,  19.0f, 1.9f,  7, 0.88f, 0.65f, 0.16f,  1.6f, 1.2f, RW_C_MID, 0, true  },
};
static const RwBladeCfg RW_NEAR_RIGHT[2] = {
    { -4.0f,  -8.0f,  22.0f, 2.0f,  7, 0.95f, 0.75f, 0.18f, -1.8f, 1.3f, RW_C_SLATE, 0, true  },
    {  3.0f,  10.0f,  29.0f, 2.3f,  8, 1.10f, 0.88f, 0.21f,  2.2f, 1.4f, RW_C_MID,   0, false },
};

/* ---- Live Ecology Query APIs (used by 1.2.0 Live Aquatic Pet AI) ---- */

static inline bool rw_jellyfish_pos(float tm, uint32_t seed, float *out_x, float *out_y) {
    if (tm < 18.0f || tm > 37.0f) return false;
    float u = (tm - 18.0f) * (1.0f / 19.0f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.14f), (1.0f - u) * (1.0f / 0.14f)));
    if (env <= 0.18f) return false;
    float pulse = rw_sinf(tm * (22.0f * RW_TAU / 55.0f));
    float baseX = rw_mixf(248.0f, 52.0f, u) + 3.2f * rw_sinf(tm * (6.0f * RW_TAU / 55.0f));
    float baseY = 56.0f + 7.5f * rw_sinf(u * RW_PI * 1.6f) - 1.6f * pulse;
    RwSurge sg = rw_surge_sample(seed, tm, baseX, baseY);
    if (out_x) *out_x = baseX + sg.vx * 0.9f;
    if (out_y) *out_y = baseY;
    return true;
}

static inline bool rw_seahorse_pos(float tm, uint32_t seed, float *out_x, float *out_y) {
    if (tm < 3.0f || tm > 16.5f) return false;
    float u = (tm - 3.0f) * (1.0f / 13.5f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.16f), (1.0f - u) * (1.0f / 0.16f)));
    if (env <= 0.18f) return false;
    float bob = rw_sinf(tm * (22.0f * RW_TAU / 55.0f));
    float baseX = rw_mixf(58.0f, 134.0f, u) + 2.4f * rw_sinf(tm * (10.0f * RW_TAU / 55.0f));
    float baseY = 142.0f - 16.0f * rw_sinf(u * RW_PI) + 3.2f * bob;
    RwSurge sg = rw_surge_sample(seed, tm, baseX, baseY);
    if (out_x) *out_x = baseX + sg.vx * 0.72f;
    if (out_y) *out_y = baseY;
    return true;
}

static inline bool rw_hermit_crab_pos_ex(float tm, const RwWorldFx *fx, float *out_x, float *out_y) {
    if (tm < 12.0f || tm > 22.5f) return false;
    float u = (tm - 12.0f) * (1.0f / 10.5f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.13f), (1.0f - u) * (1.0f / 0.13f)));
    if (env <= 0.18f) return false;
    float pace = rw_clampf(u + 0.048f * rw_sinf(u * RW_PI * 6.0f), 0.0f, 1.0f);
    float x = rw_clampf(rw_mixf(248.0f, 176.0f, pace) + (fx ? fx->crab_x_off : 0.0f), 160.0f, 258.0f);
    if (out_x) *out_x = x;
    if (out_y) *out_y = 228.0f;
    return true;
}

static inline bool rw_hermit_crab_pos(float tm, float *out_x, float *out_y) {
    return rw_hermit_crab_pos_ex(tm, NULL, out_x, out_y);
}

static inline bool rw_shrimp_pos_ex(float tm, const RwWorldFx *fx, float *out_x, float *out_y) {
    if (tm < 40.0f || tm > 51.0f) return false;
    float u = (tm - 40.0f) * (1.0f / 11.0f);
    float env = rw_smooth(rw_minf(u * (1.0f / 0.14f), (1.0f - u) * (1.0f / 0.14f)));
    if (env <= 0.18f) return false;
    float pace = rw_clampf(u + 0.035f * rw_sinf(u * RW_PI * 4.0f), 0.0f, 1.0f);
    float x = rw_clampf(rw_mixf(68.0f, 224.0f, pace) + (fx ? fx->shrimp_x_off : 0.0f), 50.0f, 256.0f);
    if (out_x) *out_x = x;
    if (out_y) *out_y = 212.0f;
    return true;
}

static inline bool rw_shrimp_pos(float tm, float *out_x, float *out_y) {
    return rw_shrimp_pos_ex(tm, NULL, out_x, out_y);
}

static inline bool rw_fish_school_pos(float tm, uint32_t seed, float *out_x, float *out_y) {
    static const struct { float period, active, yBase; uint32_t key; } schools[2] = {
        {27.5f, 13.5f,  76.0f, 1u},
        {55.0f, 16.0f, 106.0f, 2u},
    };
    for (int s = 0; s < 2; s++) {
        float shifted = (s == 0) ? tm : rw_fmod_pos(tm - 13.0f, 55.0f);
        int32_t cycle = rw_floori(shifted / schools[s].period);
        float local = shifted - (float)cycle * schools[s].period;
        if (local > schools[s].active) continue;
        float u = local / schools[s].active;
        float dir = (rw_hash(seed, 300u + schools[s].key, (uint32_t)cycle) > 0.5f) ? 1.0f : -1.0f;
        float yShift = (rw_hash(seed, 310u + schools[s].key, (uint32_t)cycle) - 0.5f) * 26.0f;
        float baseX = dir > 0.0f ? rw_mixf(18.0f, 282.0f, u) : rw_mixf(282.0f, 18.0f, u);
        if (baseX >= 44.0f && baseX <= 256.0f) {
            if (out_x) *out_x = baseX;
            if (out_y) *out_y = schools[s].yBase + yShift;
            return true;
        }
    }
    return false;
}

/* ---- Public Entrypoints (called by reef.c for dyn_bg & dyn_fg passes) ---- */

static inline void reef_world_draw_bg_ex(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                         unsigned back, uint32_t seed,
                                         const Aqd6Bubble *bubs, unsigned n_bubs,
                                         const RwWorldFx *fx) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float tm = (float)back * (1.0f / 24.0f);
    const float bl = fx ? fx->grass_bend_l : 0.0f;
    const float br = fx ? fx->grass_bend_r : 0.0f;
    rw_draw_water_surface(&c, tm, seed, bubs, n_bubs);
    rw_draw_marine_snow(&c, tm, seed, 0.0f, 0.90f);
    rw_draw_distant_schools(&c, tm, seed, fx);
    rw_draw_moon_jellyfish(&c, tm, seed, fx);
    rw_draw_mini_seahorse(&c, tm, seed, fx);
    rw_draw_grass_clump(&c, 258.0f, 0.82f, RW_FAR_RIGHT, 2, tm, seed, 10u, false, br * 0.76f);
    rw_draw_air_plane(&c, bubs, n_bubs, 2);
    rw_draw_feather_stem(&c, tm, seed, bl);
    rw_draw_grass_clump(&c, 36.0f, 0.86f, RW_FAR_LEFT, 3, tm, seed, 0u, false, bl * 0.82f);
    rw_draw_seabed_shrimp(&c, tm, fx);
    rw_draw_hermit_crab(&c, tm, fx);
    rw_draw_air_plane(&c, bubs, n_bubs, 1);
    rw_draw_marine_snow(&c, tm, seed, 0.90f, 1.03f);
}

static inline void reef_world_draw_bg(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                      unsigned back, uint32_t seed,
                                      const Aqd6Bubble *bubs, unsigned n_bubs) {
    reef_world_draw_bg_ex(dst, w, h, stride, back, seed, bubs, n_bubs, NULL);
}

static inline void reef_world_draw_fg_ex(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                         unsigned back, uint32_t seed,
                                         const Aqd6Bubble *bubs, unsigned n_bubs,
                                         const RwWorldFx *fx) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float tm = (float)back * (1.0f / 24.0f);
    const float bl = fx ? fx->grass_bend_l : 0.0f;
    const float br = fx ? fx->grass_bend_r : 0.0f;
    rw_draw_air_plane(&c, bubs, n_bubs, 0);
    rw_draw_shell_bubbles(&c, tm, seed, fx);
    rw_draw_grass_clump(&c, 44.0f, 1.15f, RW_NEAR_LEFT, 3, tm, seed, 20u, true, bl);
    rw_draw_grass_clump(&c, 254.0f, 1.14f, RW_NEAR_RIGHT, 2, tm, seed, 30u, true, br);
    rw_draw_spores(&c, fx);
    rw_draw_marine_snow(&c, tm, seed, 1.03f, 2.0f);
    rw_draw_surface_ripples(&c, bubs, n_bubs);
}

static inline void reef_world_draw_fg(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                      unsigned back, uint32_t seed,
                                      const Aqd6Bubble *bubs, unsigned n_bubs) {
    reef_world_draw_fg_ex(dst, w, h, stride, back, seed, bubs, n_bubs, NULL);
}

/* ---- 10. Expressive Cartoon Thought Clouds & Animated Frameless Emotes ---- */

/* Smooth cartoon overshoot spring: 0 -> 1.14 -> 1.00 over [0..1] */
static inline float rw_spring_pop(float u) {
    u = rw_clampf(u, 0.0f, 1.0f);
    if (u < 0.62f) {
        float t = u * (1.0f / 0.62f);
        return 1.14f * (1.0f - (1.0f - t) * (1.0f - t));
    }
    float t = (u - 0.62f) * (1.0f / 0.38f);
    return 1.14f - 0.14f * rw_smooth(t);
}

/* 2-pass signed-union circle puff with crisp uniform silhouette & opaque #000 interior */
static void rw_draw_fluffy_cloud(const RwCanvas *c, float cx, float cy,
                                 float tail_x, float tail_y, float side_sign,
                                 unsigned cloud_age, unsigned cloud_rem,
                                 uint8_t rim_col, float *out_icon_sc) {
    *out_icon_sc = 0.0f;
    const float lw = c->thick ? 1.15f : 1.05f;

    /* Graceful pop-out dissolving sparkles in final 2 ticks */
    if (cloud_rem > 0u && cloud_rem <= 2u) {
        float spread = (cloud_rem == 2u) ? 5.5f : 9.5f;
        uint8_t sc = (cloud_rem == 2u) ? RW_C_CYAN : RW_C_MARINE;
        rw_fill_circle_f(c, cx - spread, cy - 3.5f, 1.1f, sc);
        rw_fill_circle_f(c, cx + spread * 0.9f, cy - 4.5f, 1.0f, sc);
        rw_fill_circle_f(c, cx + 1.5f, cy + spread * 0.55f, 0.95f, sc);
        return;
    }

    /* Curved S-arc connecting head to cloud bottom */
    float mid_x = rw_mixf(tail_x, cx, 0.45f) + side_sign * 2.2f;
    float mid_y = rw_mixf(tail_y, cy + 10.5f, 0.55f);

    /* Pop-out shrink scale (cloud_rem = 7..3) */
    float out_sc = 1.0f;
    float lift = 0.0f;
    if (cloud_rem > 0u && cloud_rem < 8u) {
        if (cloud_rem == 7u) out_sc = 1.05f;
        else out_sc = (float)(cloud_rem - 2u) * 0.20f;
        lift = -0.65f * (float)(8u - cloud_rem);
    }

    /* Tail dot 1 (closest to head): pops at age 0..3 */
    float d1_sc = rw_spring_pop((float)(cloud_age + 1u) * (1.0f / 3.0f)) * out_sc;
    if (d1_sc > 0.15f) {
        float d1x = rw_mixf(tail_x, mid_x, 0.42f);
        float d1y = rw_mixf(tail_y, mid_y, 0.42f) + lift * 0.35f;
        float r1 = 1.55f * d1_sc;
        rw_fill_circle_f(c, d1x, d1y, r1 + lw * 0.85f, rim_col);
        if (r1 > 0.7f) rw_fill_circle_f(c, d1x, d1y, r1, 0u);
    }

    /* Tail dot 2 (medium puff): pops at age 3..6 */
    if (cloud_age >= 3u) {
        float d2_sc = rw_spring_pop((float)(cloud_age - 2u) * (1.0f / 3.5f)) * out_sc;
        if (d2_sc > 0.15f) {
            float d2x = rw_mixf(mid_x, cx, 0.32f);
            float d2y = rw_mixf(mid_y, cy + 9.5f, 0.38f) + lift * 0.65f;
            float r2 = 2.65f * d2_sc;
            rw_fill_circle_f(c, d2x, d2y, r2 + lw * 0.9f, rim_col);
            rw_fill_circle_f(c, d2x, d2y, r2, 0u);
        }
    }

    /* Main 7-puff asymmetric fluffy cloud: springs open at age 5..12 */
    if (cloud_age < 5u) return;
    float in_u = rw_clampf((float)(cloud_age - 4u) * (1.0f / 7.5f), 0.0f, 1.0f);
    float base_sc = rw_spring_pop(in_u) * out_sc;
    if (base_sc < 0.18f) return;

    /* Subtle organic squash & stretch during spring pop-in and gentle breathing */
    float sq = (in_u < 1.0f) ? (0.09f * rw_sinf(in_u * RW_PI)) : (0.025f * rw_sinf((float)cloud_age * 0.16f));
    float scx = base_sc * (1.0f + sq);
    float scy = base_sc * (1.0f - sq * 0.75f);
    float cy2 = cy + lift;

    /* 7 overlapping circular puffs forming a classic hand-drawn Disney/SpongeBob thought cloud */
    static const float puffs[7][3] = {
        {   0.0f, -4.6f, 7.6f }, /* tall center crown */
        { -10.0f, -2.8f, 6.4f }, /* upper-left puff */
        {  +9.8f, -2.2f, 6.2f }, /* upper-right puff */
        { -13.8f, +2.0f, 5.4f }, /* outer-left cheek */
        { +13.6f, +1.8f, 5.6f }, /* outer-right cheek */
        {  -6.2f, +4.8f, 6.2f }, /* lower-left base */
        {  +6.2f, +4.8f, 6.4f }, /* lower-right base */
    };
    /* Pass 1: union outer neon silhouette */
    for (int i = 0; i < 7; i++) {
        rw_fill_circle_f(c, cx + puffs[i][0] * scx, cy2 + puffs[i][1] * scy,
                         puffs[i][2] * base_sc + lw, rim_col);
    }
    /* Pass 2: carve pure opaque #000 interior -> silky smooth exterior contour, zero internal seams! */
    for (int i = 0; i < 7; i++) {
        rw_fill_circle_f(c, cx + puffs[i][0] * scx, cy2 + puffs[i][1] * scy,
                         puffs[i][2] * base_sc, 0u);
    }
    *out_icon_sc = base_sc;
}

/* ---- Expressive In-Cloud Cartoon Icons (scaled cleanly by sc during pop/morph!) ---- */

static void rw_draw_icon_wave_dots(const RwCanvas *c, float cx, float cy, unsigned tick,
                                   float sc, uint8_t hi_col, uint8_t lo_col) {
    for (int i = 0; i < 3; i++) {
        float w = rw_sinf((float)tick * 0.27f - (float)i * 1.15f);
        float bounce = w > 0.0f ? w : 0.0f;
        float x = cx + ((float)i - 1.0f) * 6.8f * sc;
        float y = cy + (1.0f - 3.2f * bounce) * sc;
        float r = (1.35f + 0.75f * bounce) * sc;
        rw_fill_circle_f(c, x, y, r, bounce > 0.45f ? hi_col : lo_col);
    }
}

static void rw_draw_icon_bulb(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    int w = c->thick ? 2 : 1;
    float s = sc;
    /* Chunky glowing yellow glass bulb */
    rw_ellipse_arc_f(c, cx, cy - 1.8f * s, 4.8f * s, 4.7f * s, -RW_PI * 1.20f, RW_PI * 0.20f, RW_C_YELLOW, w, 14);
    rw_line_f(c, cx - 3.9f * s, cy + 0.9f * s, cx - 2.3f * s, cy + 4.3f * s, RW_C_YELLOW, w);
    rw_line_f(c, cx + 3.9f * s, cy + 0.9f * s, cx + 2.3f * s, cy + 4.3f * s, RW_C_YELLOW, w);
    rw_line_f(c, cx - 2.4f * s, cy + 4.5f * s, cx + 2.4f * s, cy + 4.5f * s, RW_C_ORANGE, w);
    rw_line_f(c, cx - 1.7f * s, cy + 6.1f * s, cx + 1.7f * s, cy + 6.1f * s, RW_C_ORANGE, 1);
    /* Glowing filament */
    rw_line_f(c, cx - 1.5f * s, cy - 2.0f * s, cx, cy + 0.4f * s, RW_C_ORANGE, 1);
    rw_line_f(c, cx + 1.5f * s, cy - 2.0f * s, cx, cy + 0.4f * s, RW_C_ORANGE, 1);
    /* 5 animated radiant beams twinkling around bulb */
    float pulse = 0.5f + 0.5f * rw_sinf((float)tick * 0.36f);
    float r0 = (6.3f + 0.4f * pulse) * s, r1 = (8.2f + 1.4f * pulse) * s;
    uint8_t ray_col = pulse > 0.55f ? RW_C_CYAN : RW_C_YELLOW;
    static const float ang[5] = { -2.65f, -2.10f, -1.57f, -1.04f, -0.49f };
    for (int i = 0; i < 5; i++) {
        float ca = rw_cosf(ang[i]), sa = rw_sinf(ang[i]);
        rw_line_f(c, cx + r0 * ca, (cy - 1.5f * s) + r0 * sa,
                     cx + r1 * ca, (cy - 1.5f * s) + r1 * sa, ray_col, 1);
    }
}

/* Cute mini SpongeBob face inside Plankton's cloud! ("Thinking of SpongeBob!") */
static void rw_draw_icon_sb_face(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    int w = c->thick ? 2 : 1;
    float s = sc;
    float tilt = rw_sinf((float)tick * 0.18f) * 0.65f * s;
    float x0 = cx - 6.8f * s, x1 = cx + 6.8f * s;
    float y0 = cy - 5.6f * s + tilt, y1 = cy + 4.4f * s + tilt;
    /* Bold yellow SpongeBob square outline */
    rw_line_f(c, x0, y0, x1, y0, RW_C_YELLOW, w);
    rw_line_f(c, x1, y0, x1, y1, RW_C_YELLOW, w);
    rw_line_f(c, x1, y1, x0, y1, RW_C_YELLOW, w);
    rw_line_f(c, x0, y1, x0, y0, RW_C_YELLOW, w);
    /* Two big bright cyan SpongeBob eyes + tiny pupils */
    rw_ellipse_arc_f(c, cx - 2.6f * s, cy - 1.6f * s + tilt, 2.05f * s, 2.05f * s, 0.0f, RW_TAU, RW_C_CYAN, 1, 10);
    rw_ellipse_arc_f(c, cx + 2.6f * s, cy - 1.6f * s + tilt, 2.05f * s, 2.05f * s, 0.0f, RW_TAU, RW_C_CYAN, 1, 10);
    rw_fill_circle_f(c, cx - 2.5f * s, cy - 1.6f * s + tilt, 0.7f * s, RW_C_YELLOW);
    rw_fill_circle_f(c, cx + 2.5f * s, cy - 1.6f * s + tilt, 0.7f * s, RW_C_YELLOW);
    /* Cheerful smile + 2 iconic buck teeth + signature tiny red tie below! */
    rw_quad_f(c, cx - 3.6f * s, cy + 1.4f * s + tilt, cx, cy + 3.6f * s + tilt,
                 cx + 3.6f * s, cy + 1.4f * s + tilt, RW_C_ORANGE, 1, 4);
    rw_line_f(c, cx - 1.3f * s, cy + 2.6f * s + tilt, cx - 1.3f * s, cy + 3.6f * s + tilt, RW_C_YELLOW, 1);
    rw_line_f(c, cx + 1.3f * s, cy + 2.6f * s + tilt, cx + 1.3f * s, cy + 3.6f * s + tilt, RW_C_YELLOW, 1);
    rw_line_f(c, cx, cy + 4.8f * s + tilt, cx, cy + 6.4f * s + tilt, RW_C_RED, w);
}

/* Cute mini Plankton face inside SpongeBob's cloud! ("Thinking of / inviting Plankton!") */
static void rw_draw_icon_pk_face(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    int w = c->thick ? 2 : 1;
    float s = sc;
    float bob = rw_sinf((float)tick * 0.20f) * 0.7f * s;
    float y = cy + 1.2f * s + bob;
    /* Neon green capsule body */
    rw_ellipse_arc_f(c, cx, y, 3.8f * s, 5.2f * s, 0.0f, RW_TAU, RW_C_GREEN, w, 14);
    /* Two cute curving antennae */
    rw_quad_f(c, cx - 1.4f * s, y - 4.8f * s, cx - 2.8f * s, y - 7.8f * s, cx - 4.2f * s, y - 8.6f * s, RW_C_GREEN, 1, 3);
    rw_quad_f(c, cx + 1.4f * s, y - 4.8f * s, cx + 2.8f * s, y - 7.8f * s, cx + 4.2f * s, y - 8.6f * s, RW_C_GREEN, 1, 3);
    /* Signature big yellow cyclops eye with red pupil */
    rw_ellipse_arc_f(c, cx, y - 0.8f * s, 2.0f * s, 2.4f * s, 0.0f, RW_TAU, RW_C_YELLOW, 1, 10);
    rw_fill_circle_f(c, cx, y - 0.8f * s, 0.95f * s, RW_C_RED);
}

/* Curious cartoon glancing eyes (looking left <-> right: "Let me go explore!") */
static void rw_draw_icon_eyes(const RwCanvas *c, float cx, float cy, unsigned tick,
                              float sc, uint8_t pupil_col) {
    int w = c->thick ? 2 : 1;
    float s = sc;
    float look = rw_sinf((float)tick * 0.19f) * 1.55f * s;
    for (int side = -1; side <= 1; side += 2) {
        float ex = cx + (float)side * 4.6f * s;
        rw_ellipse_arc_f(c, ex, cy, 3.3f * s, 4.5f * s, 0.0f, RW_TAU, RW_C_CYAN, w, 14);
        rw_fill_circle_f(c, ex + look, cy + 0.3f * s, 1.55f * s, pupil_col);
    }
}

static void rw_draw_icon_bubble(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    int w = c->thick ? 2 : 1;
    float s = sc;
    float bob = rw_sinf((float)tick * 0.22f) * 1.1f * s;
    rw_ellipse_arc_f(c, cx - 2.4f * s, cy + 0.8f * s - bob, 5.2f * s, 5.2f * s, 0.0f, RW_TAU, RW_C_CYAN, w, 16);
    rw_ellipse_arc_f(c, cx - 2.4f * s, cy + 0.8f * s - bob, 3.0f * s, 3.0f * s, 1.10f * RW_PI, 1.48f * RW_PI, RW_C_YELLOW, 1, 5);
    rw_ellipse_arc_f(c, cx + 6.4f * s, cy - 3.2f * s + bob, 2.5f * s, 2.5f * s, 0.0f, RW_TAU, RW_C_FOAM, 1, 10);
}

static void rw_draw_icon_jelly(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    float s = sc;
    float p = rw_sinf((float)tick * 0.24f);
    float rx = (6.6f + 0.7f * p) * s, ry = (4.4f - 0.55f * p) * s;
    rw_ellipse_arc_f(c, cx, cy - 0.8f * s, rx, ry, RW_PI, RW_TAU, RW_C_CYAN, c->thick ? 2 : 1, 14);
    rw_line_f(c, cx - rx, cy - 0.8f * s, cx + rx, cy - 0.8f * s, RW_C_FOAM, 1);
    rw_ellipse_arc_f(c, cx, cy - 1.3f * s, rx * 0.56f, ry * 0.52f, RW_PI * 1.15f, RW_PI * 1.85f, RW_C_YELLOW, 1, 6);
    for (int t = -1; t <= 1; t++) {
        float ox = (float)t * 3.2f * s;
        float w1 = 1.4f * s * rw_sinf((float)tick * 0.25f + (float)t * 1.3f);
        rw_quad_f(c, cx + ox, cy - 0.6f * s, cx + ox + w1, cy + 2.8f * s, cx + ox - w1 * 0.7f, cy + 6.2f * s, RW_C_FOAM, 1, 4);
    }
}

static void rw_draw_icon_seahorse(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    float s = sc * 1.12f;
    float y = cy + rw_sinf((float)tick * 0.22f) * 0.9f * sc;
    int w = c->thick ? 2 : 1;
    rw_line_f(c, cx + 5.6f * s, y - 4.0f * s, cx + 2.3f * s, y - 4.6f * s, RW_C_CYAN, w);
    rw_quad_f(c, cx + 2.3f * s, y - 4.6f * s, cx - 1.4f * s, y - 6.8f * s, cx - 2.6f * s, y - 3.2f * s, RW_C_CYAN, w, 4);
    rw_quad_f(c, cx - 2.6f * s, y - 3.2f * s, cx - 4.4f * s, y + 0.4f * s, cx - 1.6f * s, y + 3.8f * s, RW_C_CYAN, w, 4);
    rw_quad_f(c, cx - 1.6f * s, y + 3.8f * s, cx - 3.4f * s, y + 6.8f * s, cx + 0.6f * s, y + 5.8f * s, RW_C_CYAN, w, 4);
    rw_quad_f(c, cx + 0.6f * s, y + 5.8f * s, cx + 3.8f * s, y + 1.4f * s, cx + 1.9f * s, y - 2.2f * s, RW_C_CYAN, w, 4);
    rw_line_f(c, cx + 1.9f * s, y - 2.2f * s, cx + 5.4f * s, y - 3.2f * s, RW_C_CYAN, 1);
    rw_fill_circle_f(c, cx + 0.4f * s, y - 4.0f * s, 1.1f * sc, RW_C_YELLOW);
}

static void rw_draw_icon_crab(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    float s = sc * 1.15f;
    float step = rw_sinf((float)tick * 0.30f) * 0.8f * sc;
    int w = c->thick ? 2 : 1;
    /* Bold muted-rose spiral conch shell */
    rw_quad_f(c, cx - 2.8f * s, cy - 1.2f * s, cx + 0.6f * s, cy - 6.8f * s, cx + 7.2f * s, cy - 3.5f * s, RW_C_ROSE, w, 5);
    rw_quad_f(c, cx + 7.2f * s, cy - 3.5f * s, cx + 4.6f * s, cy + 2.8f * s, cx - 2.4f * s, cy + 2.0f * s, RW_C_ROSE, w, 5);
    rw_quad_f(c, cx - 2.4f * s, cy + 2.0f * s, cx - 3.8f * s, cy + 0.2f * s, cx - 2.8f * s, cy - 1.2f * s, RW_C_ROSE, w, 3);
    rw_quad_f(c, cx + 1.4f * s, cy - 4.8f * s, cx + 3.0f * s, cy - 1.8f * s, cx + 1.0f * s, cy + 1.6f * s, RW_C_ROSE, 1, 3);
    /* Peeking cyan carapace + eyes + tiny legs */
    rw_line_f(c, cx - 3.0f * s, cy + 0.2f * s, cx - 6.4f * s, cy + 1.5f * s + step, RW_C_CRAB, 1);
    rw_line_f(c, cx - 1.2f * s, cy + 2.0f * s, cx - 3.8f * s, cy + 4.5f * s - step, RW_C_CRAB, 1);
    rw_line_f(c, cx - 4.6f * s, cy - 0.6f * s, cx - 6.2f * s, cy - 3.4f * s, RW_C_CRAB, 1);
    rw_line_f(c, cx - 2.6f * s, cy - 1.4f * s, cx - 3.2f * s, cy - 4.2f * s, RW_C_CRAB, 1);
    rw_fill_circle_f(c, cx - 6.2f * s, cy - 3.7f * s, 1.05f * sc, RW_C_CYAN);
    rw_fill_circle_f(c, cx - 3.2f * s, cy - 4.4f * s, 1.05f * sc, RW_C_CYAN);
}

static void rw_draw_icon_shrimp(const RwCanvas *c, float cx, float cy, unsigned tick, float sc) {
    float s = sc * 1.12f;
    float ant = rw_sinf((float)tick * 0.28f) * 1.6f * sc;
    int w = c->thick ? 2 : 1;
    rw_quad_f(c, cx - 6.4f * s, cy + 1.8f * s, cx - 1.0f * s, cy - 3.8f * s, cx + 4.8f * s, cy - 0.8f * s, RW_C_CYAN, w, 5);
    rw_quad_f(c, cx + 4.8f * s, cy - 0.8f * s, cx + 0.2f * s, cy + 1.2f * s, cx - 6.4f * s, cy + 1.8f * s, RW_C_MARINE, 1, 4);
    rw_line_f(c, cx - 6.2f * s, cy + 1.8f * s, cx - 8.8f * s, cy + 0.2f * s, RW_C_MARINE, 1);
    rw_line_f(c, cx - 6.2f * s, cy + 1.8f * s, cx - 8.6f * s, cy + 3.2f * s, RW_C_MARINE, 1);
    rw_quad_f(c, cx + 4.8f * s, cy - 1.0f * s, cx + 7.6f * s, cy - 4.4f * s + ant, cx + 9.4f * s, cy - 5.6f * s + ant, RW_C_CYAN, 1, 3);
    rw_line_f(c, cx - 1.5f * s, cy + 1.6f * s, cx - 2.2f * s, cy + 4.4f * s, RW_C_MARINE, 1);
    rw_line_f(c, cx + 1.2f * s, cy + 1.2f * s, cx + 0.8f * s, cy + 4.2f * s, RW_C_MARINE, 1);
    rw_fill_circle_f(c, cx + 3.4f * s, cy - 0.6f * s, 1.05f * sc, RW_C_YELLOW);
}

/* ---- Anatomically Grounded, Animated Frameless Comic Emotes ---- */

static inline float rw_emote_scale(unsigned age, unsigned rem) {
    float s = rw_spring_pop((float)(age + 1u) * (1.0f / 6.0f));
    if (rem > 0u && rem < 6u) s *= (float)rem * (1.0f / 6.0f);
    return s;
}

/* Tilted bold cartoon '?' with expressive rocking motion */
static void rw_draw_emote_question(const RwCanvas *c, float cx, float cy, float side_sign,
                                   unsigned tick, unsigned age, unsigned rem, uint8_t col) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 3 : 2;
    float ang = side_sign * 0.20f + 0.09f * rw_sinf((float)tick * 0.22f);
    float ca = rw_cosf(ang) * sc, sa = rw_sinf(ang) * sc;
    /* Sample curved question hook in local space, rotate around (cx, cy) */
    float px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 10; i++) {
        float a = -RW_PI * 0.92f + (float)i * (RW_PI * 1.28f / 10.0f);
        float lx = 4.8f * rw_cosf(a), ly = -4.6f + 4.3f * rw_sinf(a);
        float wx = cx + lx * ca - ly * sa;
        float wy = cy + lx * sa + ly * ca;
        if (i > 0) rw_line_f(c, px, py, wx, wy, col, w);
        px = wx; py = wy;
    }
    float s0x = cx + (2.0f * ca - (-0.8f) * sa), s0y = cy + (2.0f * sa + (-0.8f) * ca);
    float s1x = cx + (0.0f * ca - (2.0f) * sa),  s1y = cy + (0.0f * sa + (2.0f) * ca);
    float s2x = cx + (0.0f * ca - (3.8f) * sa),  s2y = cy + (0.0f * sa + (3.8f) * ca);
    rw_line_f(c, s0x, s0y, s1x, s1y, col, w);
    rw_line_f(c, s1x, s1y, s2x, s2y, col, w);
    float dx = cx - 7.4f * sa, dy = cy + 7.4f * ca;
    rw_fill_circle_f(c, dx, dy, 1.85f * sc, col);
}

/* Dynamic tilted comic '!' with 3 fanning shock-rays */
static void rw_draw_emote_exclaim(const RwCanvas *c, float cx, float cy, float side_sign,
                                  unsigned tick, unsigned age, unsigned rem,
                                  uint8_t col, uint8_t spark_col) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 3 : 2;
    float ang = side_sign * 0.18f;
    float ca = rw_cosf(ang) * sc, sa = rw_sinf(ang) * sc;
    float jump = (age < 8u && (age & 2u)) ? -1.4f : 0.0f;
    float y = cy + jump;
    /* Bold tapered exclamation bar */
    float tx = cx - (-8.0f) * sa, ty = y + (-8.0f) * ca;
    float bx = cx - ( 1.8f) * sa, by = y + ( 1.8f) * ca;
    rw_line_f(c, tx, ty, bx, by, col, w);
    rw_fill_circle_f(c, tx, ty, 1.7f * sc, col);
    rw_fill_circle_f(c, cx - 5.8f * sa, y + 5.8f * ca, 1.9f * sc, col);
    /* 3 crisp comic shock-rays radiating outward */
    if (age < 18u || (tick & 4u)) {
        float pulse = 1.0f + 0.12f * rw_sinf((float)tick * 0.45f);
        static const float ray_a[3] = { -2.40f, -1.57f, -0.74f };
        for (int i = 0; i < 3; i++) {
            float ra = ray_a[i] + ang;
            float r0 = 4.6f * sc, r1 = 9.4f * sc * pulse;
            rw_line_f(c, tx + r0 * rw_cosf(ra), ty + r0 * rw_sinf(ra),
                         tx + r1 * rw_cosf(ra), ty + r1 * rw_sinf(ra), spark_col, 1);
        }
    }
}

/* Floating twin neon hearts drifting gently upward with lub-dub beat */
static void rw_draw_emote_heart(const RwCanvas *c, float cx, float cy, float side_sign,
                                unsigned tick, unsigned age, unsigned rem, uint8_t col) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 2 : 1;
    float drift = -rw_minf(7.0f, (float)age * 0.24f);
    float sway = rw_sinf((float)tick * 0.18f) * 1.4f;
    float beat = 1.0f + 0.10f * rw_sinf((float)tick * 0.32f);
    float s = sc * beat;
    float x = cx + sway, y = cy + drift;
    static const float hx[10] = {  0.0f, -2.5f, -5.6f, -6.4f, -4.6f,  0.0f,  4.6f,  6.4f,  5.6f,  2.5f };
    static const float hy[10] = { -2.2f, -5.4f, -5.2f, -2.0f,  1.4f,  5.6f,  1.4f, -2.0f, -5.2f, -5.4f };
    float vx[10], vy[10];
    for (int i = 0; i < 10; i++) {
        vx[i] = x + hx[i] * s;
        vy[i] = y + hy[i] * s;
    }
    rw_fill_poly_f(c, vx, vy, 10, 0u);
    rw_stroke_closed_poly_f(c, vx, vy, 10, col, w);
    /* Cute trailing companion mini-heart */
    if (age >= 5u) {
        float s2 = sc * 0.48f;
        float x2 = cx + side_sign * 8.5f - sway * 0.6f;
        float y2 = cy + 4.5f + drift * 0.7f;
        for (int i = 0; i < 10; i++) {
            vx[i] = x2 + hx[i] * s2;
            vy[i] = y2 + hy[i] * s2;
        }
        rw_stroke_closed_poly_f(c, vx, vy, 10, RW_C_ROSE, 1);
    }
}

/* Dancing twin musical notes floating cheerily upward */
static void rw_draw_emote_note(const RwCanvas *c, float cx, float cy, float side_sign,
                               unsigned tick, unsigned age, unsigned rem, uint8_t col) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 2 : 1;
    float lift = -rw_minf(5.5f, (float)age * 0.18f);
    float b1 = rw_sinf((float)tick * 0.28f) * 1.6f;
    float x1 = cx, y1 = cy + lift + b1;
    rw_fill_circle_f(c, x1 - 2.2f * sc, y1 + 4.2f * sc, 2.3f * sc, col);
    rw_line_f(c, x1, y1 + 3.8f * sc, x1, y1 - 5.8f * sc, col, w);
    rw_quad_f(c, x1, y1 - 5.8f * sc, x1 + 5.2f * sc, y1 - 4.4f * sc, x1 + 4.8f * sc, y1 - 0.5f * sc, col, w, 4);
    /* Second smaller dancing note */
    if (age >= 4u) {
        float b2 = rw_sinf((float)tick * 0.28f + 2.2f) * 1.4f;
        float s2 = sc * 0.72f;
        float x2 = cx + side_sign * 9.0f, y2 = cy + 2.5f + lift * 0.8f + b2;
        rw_fill_circle_f(c, x2 - 2.0f * s2, y2 + 4.0f * s2, 2.1f * s2, RW_C_CYAN);
        rw_line_f(c, x2, y2 + 3.6f * s2, x2, y2 - 5.4f * s2, RW_C_CYAN, 1);
        rw_line_f(c, x2, y2 - 5.4f * s2, x2 + 3.8f * s2, y2 - 3.6f * s2, RW_C_CYAN, 1);
    }
}

/* Temple-anchored anime sweat drop sliding smoothly next to brow/cheek! */
static void rw_draw_emote_sweat(const RwCanvas *c, float cx, float cy,
                                unsigned age, unsigned rem) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 2 : 1;
    float slide = rw_minf(7.0f, (float)age * 0.28f);
    float y = cy + slide;
    const float r = 3.7f * sc;
    /* Bold #000 halo + smooth anime teardrop silhouette + crisp cyan/yellow glint */
    rw_fill_circle_f(c, cx, y + 1.4f * sc, r + 1.4f, 0u);
    rw_line_f(c, cx, y - 7.2f * sc, cx - r, y + 1.4f * sc, RW_C_CYAN, w);
    rw_line_f(c, cx, y - 7.2f * sc, cx + r, y + 1.4f * sc, RW_C_CYAN, w);
    rw_ellipse_arc_f(c, cx, y + 1.4f * sc, r, r, 0.0f, RW_PI, RW_C_CYAN, w, 12);
    rw_ellipse_arc_f(c, cx, y + 1.4f * sc, r * 0.56f, r * 0.56f, RW_PI * 0.18f, RW_PI * 0.68f, RW_C_YELLOW, 1, 5);
}

/* Radiant golden concave star + dynamic ! on feeding */
static void rw_draw_emote_feed(const RwCanvas *c, float cx, float cy,
                               unsigned tick, unsigned age, unsigned rem) {
    float sc = rw_emote_scale(age, rem);
    if (sc < 0.18f) return;
    int w = c->thick ? 2 : 1;
    float r = (5.4f + 0.9f * rw_sinf((float)tick * 0.36f)) * sc;
    float m = r * 0.32f;
    float vx[8] = { cx, cx + m, cx + r, cx + m, cx, cx - m, cx - r, cx - m };
    float vy[8] = { cy - r, cy - m, cy, cy + m, cy + r, cy + m, cy, cy - m };
    rw_fill_poly_f(c, vx, vy, 8, 0u);
    rw_stroke_closed_poly_f(c, vx, vy, 8, RW_C_YELLOW, w);
    rw_fill_circle_f(c, cx, cy, 1.4f * sc, RW_C_ORANGE);
    rw_line_f(c, cx + 8.6f * sc, cy - 5.6f * sc, cx + 8.6f * sc, cy + 1.4f * sc, RW_C_YELLOW, w + 1);
    rw_fill_circle_f(c, cx + 8.6f * sc, cy + 4.4f * sc, 1.4f * sc, RW_C_ORANGE);
}

static void rw_draw_one_thought(const RwCanvas *c, uint8_t kind, float anchor_x, float head_y,
                                float side_sign, unsigned tick,
                                unsigned cloud_age, unsigned cloud_rem, unsigned icon_age) {
    const bool is_pk = (head_y > 110.0f);
    const float bob = rw_sinf((float)tick * 0.14f + (side_sign > 0.0f ? 0.0f : 1.1f)) * 1.5f;
    const float bx = rw_clampf(anchor_x + side_sign * 24.0f, 26.0f, 274.0f);
    const float by = rw_clampf(head_y - 33.0f + bob, 48.0f, 92.0f);
    /* Start tail bubbles cleanly above Plankton's antenna crown (y=108) or SpongeBob's upper corner */
    const float tx = anchor_x + side_sign * 8.0f;
    const float ty = is_pk ? (head_y - 9.0f) : (head_y - 2.0f);

    /* Frameless comic emotes float cleanly ABOVE Plankton's antennae or beside SpongeBob's brow! */
    const float ex = rw_clampf(anchor_x + side_sign * (is_pk ? 16.0f : 19.0f), 18.0f, 282.0f);
    const float ey = is_pk
        ? rw_clampf(head_y - 36.0f + bob * 0.6f, 46.0f, 88.0f)
        : rw_clampf(head_y - 14.0f + bob * 0.6f, 52.0f, 98.0f);

    if (rw_thought_cloud_group(kind) != 0u) {
        float c_sc = 0.0f;
        rw_draw_fluffy_cloud(c, bx, by, tx, ty, side_sign, cloud_age, cloud_rem, RW_C_MARINE, &c_sc);
        if (c_sc < 0.52f) return;
        /* In-cloud icon springs open smoothly when morphing from DOTS -> TARGET! */
        float i_sc = c_sc * rw_spring_pop((float)(icon_age + 1u) * (1.0f / 6.0f));
        float cy2 = by + ((cloud_rem > 0u && cloud_rem < 8u) ? -0.65f * (float)(8u - cloud_rem) : 0.0f);
        switch (kind) {
            case RW_TH_PK_DOTS:     rw_draw_icon_wave_dots(c, bx, cy2, tick, i_sc, RW_C_GREEN, RW_C_CYAN); break;
            case RW_TH_PK_BULB:     rw_draw_icon_bulb(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_FRIEND:   rw_draw_icon_sb_face(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_EYES:     rw_draw_icon_eyes(c, bx, cy2, tick, i_sc, RW_C_GREEN); break;
            case RW_TH_PK_BUBBLE:   rw_draw_icon_bubble(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_JELLY:    rw_draw_icon_jelly(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_SEAHORSE: rw_draw_icon_seahorse(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_CRAB:     rw_draw_icon_crab(c, bx, cy2, tick, i_sc); break;
            case RW_TH_PK_SHRIMP:   rw_draw_icon_shrimp(c, bx, cy2, tick, i_sc); break;
            case RW_TH_SB_DOTS:     rw_draw_icon_wave_dots(c, bx, cy2, tick, i_sc, RW_C_YELLOW, RW_C_CYAN); break;
            case RW_TH_SB_BUBBLE:   rw_draw_icon_bubble(c, bx, cy2, tick, i_sc); break;
            case RW_TH_SB_JELLY:    rw_draw_icon_jelly(c, bx, cy2, tick, i_sc); break;
            case RW_TH_SB_FRIEND:   rw_draw_icon_pk_face(c, bx, cy2, tick, i_sc); break;
            case RW_TH_SB_EYES:     rw_draw_icon_eyes(c, bx, cy2, tick, i_sc, RW_C_YELLOW); break;
            default: break;
        }
        return;
    }

    switch (kind) {
        case RW_TH_PK_QUESTION:
            rw_draw_emote_question(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_CYAN);
            break;
        case RW_TH_PK_EXCLAIM:
            rw_draw_emote_exclaim(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_YELLOW, RW_C_CYAN);
            break;
        case RW_TH_PK_HEART:
            rw_draw_emote_heart(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_ROSE);
            break;
        case RW_TH_PK_NOTE:
            rw_draw_emote_note(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_GREEN);
            break;
        case RW_TH_PK_SWEAT: {
            /* Anchored cleanly in open water beside Plankton's temple/brow (tracks float_y!) */
            float sx = rw_clampf(anchor_x + 22.0f, 18.0f, 282.0f);
            float sy = rw_clampf(head_y + 34.0f, 92.0f, 160.0f);
            rw_draw_emote_sweat(c, sx, sy, icon_age, cloud_rem);
            break;
        }
        case RW_TH_SB_QUESTION:
            rw_draw_emote_question(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_YELLOW);
            break;
        case RW_TH_SB_EXCLAIM:
            rw_draw_emote_exclaim(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_YELLOW, RW_C_ORANGE);
            break;
        case RW_TH_SB_HEART:
            rw_draw_emote_heart(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_RED);
            break;
        case RW_TH_SB_NOTE:
            rw_draw_emote_note(c, ex, ey, side_sign, tick, icon_age, cloud_rem, RW_C_YELLOW);
            break;
        case RW_TH_SB_SILENT: {
            float sc = rw_emote_scale(icon_age, cloud_rem);
            if (sc > 0.2f) rw_draw_icon_wave_dots(c, ex, ey, tick, sc * 0.85f, RW_C_CYAN, RW_C_MARINE);
            break;
        }
        case RW_TH_PK_FEED:
            rw_draw_emote_feed(c, ex, ey, tick, icon_age, cloud_rem);
            break;
        default:
            break;
    }
}

static inline void reef_world_draw_thought_ex(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                              uint8_t code, float pk_x, float pk_dy,
                                              bool has_guest, float sb_x, float sb_dy,
                                              unsigned tick,
                                              unsigned cloud_age, unsigned cloud_rem, unsigned icon_age) {
    if (!code) return;
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float pk_hy = rw_clampf(118.0f + pk_dy, 74.0f, 126.0f);
    const float sb_hy = rw_clampf(106.0f + sb_dy, 74.0f, 114.0f);
    /* Place each thought cloud away from the other character so clouds never collide! */
    const float pk_side = has_guest ? ((pk_x <= sb_x) ? -1.0f : 1.0f) : ((pk_x < 145.0f) ? 1.0f : -1.0f);
    const float sb_side = (sb_x > 246.0f) ? -1.0f : ((has_guest && sb_x < pk_x) ? -1.0f : 1.0f);

    if (code == RW_TH_BOTH_BUBBLE) {
        unsigned pk_ia = (cloud_age > icon_age) ? 16u : icon_age;
        rw_draw_one_thought(&c, RW_TH_PK_BUBBLE, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, pk_ia);
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, RW_TH_SB_BUBBLE, sb_x, sb_hy, sb_side, tick + 5u, icon_age, cloud_rem, icon_age);
        return;
    }
    if (code == RW_TH_BOTH_JELLY) {
        unsigned pk_ia = (cloud_age > icon_age) ? 16u : icon_age;
        rw_draw_one_thought(&c, RW_TH_PK_JELLY, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, pk_ia);
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, RW_TH_SB_JELLY, sb_x, sb_hy, sb_side, tick + 5u, icon_age, cloud_rem, icon_age);
        return;
    }
    if (code == RW_TH_BOTH_FEED) {
        rw_draw_one_thought(&c, RW_TH_PK_FEED, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, icon_age);
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, RW_TH_PK_FEED, sb_x, sb_hy - 2.0f, sb_side, tick + 3u, cloud_age, cloud_rem, icon_age);
        return;
    }
    if (code == RW_TH_BOTH_HEART) {
        rw_draw_one_thought(&c, RW_TH_PK_HEART, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, icon_age);
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, RW_TH_SB_HEART, sb_x, sb_hy - 2.0f, sb_side, tick + 4u, cloud_age, cloud_rem, icon_age);
        return;
    }
    if (code == RW_TH_BOTH_EXCLAIM) {
        rw_draw_one_thought(&c, RW_TH_PK_EXCLAIM, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, icon_age);
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, RW_TH_SB_EXCLAIM, sb_x, sb_hy - 2.0f, sb_side, tick + 2u, cloud_age, cloud_rem, icon_age);
        return;
    }

    const bool is_sb = (code >= RW_TH_SB_DOTS && code <= RW_TH_SB_FRIEND) ||
                       (code >= RW_TH_SB_QUESTION && code <= RW_TH_SB_SILENT) ||
                       code == RW_TH_SB_EYES;
    if (is_sb) {
        if (has_guest && sb_x >= 16.0f && sb_x <= 284.0f)
            rw_draw_one_thought(&c, code, sb_x, sb_hy, sb_side, tick, cloud_age, cloud_rem, icon_age);
    } else {
        rw_draw_one_thought(&c, code, pk_x, pk_hy, pk_side, tick, cloud_age, cloud_rem, icon_age);
    }
}

static inline void reef_world_draw_thought(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                           uint8_t code, int hx, bool has_guest, int gx,
                                           unsigned tick,
                                           unsigned cloud_age, unsigned cloud_rem, unsigned icon_age) {
    reef_world_draw_thought_ex(dst, w, h, stride, code, (float)hx, 0.0f,
                               has_guest, (float)(170 + gx), 0.0f,
                               tick, cloud_age, cloud_rem, icon_age);
}

/* ---- 11. 1.4.5 Cohesive Hand-Drawn Expression Controller State & Soap Bubbles ---- */

enum {
    RW_MOUTH_NEUTRAL = 0,
    RW_MOUTH_SCOWL   = 1,
    RW_MOUTH_GASP    = 2,
    RW_MOUTH_WHISTLE = 3,
    RW_MOUTH_YAWN    = 4,
    RW_MOUTH_SMUG    = 5,
};

typedef struct {
    float   gx, gy;      /* Continuous attention gaze vector driving authentic hand-drawn gaze frames */
    float   blink;       /* 0.0=open .. 1.0=closed driving authentic hand-drawn blink curves */
    float   lid_top;     /* 0.0..0.55 upper eyelid mood driving authentic hand-drawn half-lid frames */
    float   lid_bot;     /* 0.0..0.40 lower eyelid warmth driving authentic hand-drawn ^ ^ smile eyes */
    float   brow_lift;
    float   brow_tilt;
    float   brow_asym;
    float   pupil_sc;
    float   ant_l;
    float   ant_r;
    float   ant_sway;
    float   mouth_open;
    uint8_t mouth_mode;
} RwFaceRig;

/* 1.4.7 Classic Bikini Bottom Bubble Wand (drawn BEFORE SpongeBob cel -> 100% true hand occlusion & zero character pixel touch!) */
static inline void reef_world_draw_sb_wand(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                           float sb_x, int face, uint16_t sprite_id,
                                           unsigned blow_phase, uint8_t blow_style) {
    float grip_r = 0.0f, grip_y = 0.0f, ring_r = 0.0f, ring_y = 0.0f;
    switch (sprite_id) {
        case 302u: grip_r = 52.8f; grip_y = 182.2f; ring_r = 46.2f; ring_y = 160.0f; break;
        case 303u: grip_r = 59.1f; grip_y = 179.0f; ring_r = 49.4f; ring_y = 153.2f; break;
        case 304u: grip_r = 62.2f; grip_y = 180.8f; ring_r = 50.5f; ring_y = 151.6f; break;
        case 305u: grip_r = 62.8f; grip_y = 181.4f; ring_r = 50.9f; ring_y = 151.4f; break;
        case 306u: grip_r = 62.8f; grip_y = 180.3f; ring_r = 50.9f; ring_y = 151.0f; break;
        case 307u: grip_r = 54.1f; grip_y = 184.0f; ring_r = 47.0f; ring_y = 162.0f; break;
        default:   return;
    }
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float fdir  = (face > 0) ? 1.0f : -1.0f;
    const float sym_x = sb_x + 2.19f;
    const float gx    = sym_x + fdir * grip_r;
    const float gy    = grip_y;
    const float wx    = sym_x + fdir * ring_r;
    const float wy    = ring_y;
    const int   lw    = c.thick ? 2 : 1;

    /* Unit vector along wand shaft (ring -> grip) so bottom handle extends cleanly below palm */
    float dx = gx - wx, dy = gy - wy;
    float inv_l = 1.0f / (rw_sqrtf(dx * dx + dy * dy) + 0.001f);
    float ux = dx * inv_l, uy = dy * inv_l;

    /* 1) Classic pink Bikini Bottom bubble-wand shaft, pommel & neck collar */
    float bx = gx + ux * 5.6f, by = gy + uy * 5.6f;
    float nx = wx + ux * 4.6f, ny = wy + uy * 4.6f;
    rw_line_f(&c, bx, by, nx, ny, RW_C_ROSE, lw);
    rw_fill_circle_f(&c, bx, by, 1.05f, RW_C_ROSE);
    rw_line_f(&c, nx - uy * 1.9f, ny + ux * 1.9f, nx + uy * 1.9f, ny - ux * 1.9f, RW_C_ROSE, 1);

    /* 2) 3/4-perspective oval bubble-wand loop + shimmering cyan soap film */
    rw_fill_circle_f(&c, wx, wy, 2.5f, 0u);
    rw_ellipse_arc_f(&c, wx, wy, 2.8f, 4.6f, 0.0f, RW_TAU, RW_C_ROSE, lw, 14);
    if (blow_phase >= 4u && blow_phase <= 22u) {
        rw_line_f(&c, wx - fdir * 0.4f, wy - 2.6f, wx + fdir * 0.5f, wy + 2.5f, RW_C_CYAN, 1);
    }

    /* 3) Active blowing breeze lines & live soap-film bubble bulging out of the wand loop! */
    bool puff1 = (blow_phase >= 8u  && blow_phase <= 11u);
    bool puff2 = (blow_phase >= 16u && blow_phase <= 19u);
    if (puff1 || puff2) {
        float u = puff1 ? ((float)(blow_phase - 7u) * 0.25f)
                        : ((float)(blow_phase - 15u) * 0.25f);
        /* Delicate animated breath breeze lines in open water (3.8 px clear of yellow face!) */
        float mx0 = sym_x + fdir * (36.0f + 1.8f * u);
        float mx1 = wx - fdir * 3.0f;
        rw_line_f(&c, mx0, 148.8f, mx1, wy - 1.1f, RW_C_CYAN, 1);
        rw_line_f(&c, mx0 + fdir * 1.4f, 151.0f, mx1, wy + 1.2f, RW_C_MARINE, 1);

        /* Bubble inflating outward from the outer side of the wand loop before detaching! */
        float br = (puff1 ? (1.3f + 2.1f * u) : (1.5f + 3.2f * u));
        float bcx = wx + fdir * (1.2f + br * 0.82f);
        float bcy = wy - 0.5f * u;
        uint8_t rim = (puff2 && blow_style == 2u) ? RW_C_ROSE : RW_C_CYAN;
        rw_fill_circle_f(&c, bcx, bcy, br + 0.5f, 0u);
        rw_ellipse_arc_f(&c, bcx, bcy, br * 1.06f, br * 0.94f, 0.0f, RW_TAU, rim, lw, 12);
        if (br >= 2.2f) {
            rw_ellipse_arc_f(&c, bcx - fdir * br * 0.26f, bcy - br * 0.26f,
                             br * 0.26f, br * 0.22f, 0.0f, RW_TAU, RW_C_YELLOW, 1, 6);
        }
    }
}

/* Shimmering interactive soap bubble blown by SpongeBob (Normal / Giant Wobbling Rainbow / Heart + Surface Ripple!) */
static inline void reef_world_draw_soap_bubble_ex(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                                  float x, float y, float r, uint8_t pop_age,
                                                  uint8_t kind, uint8_t age) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    /* Expanding water-surface ripple when a blown soap bubble reaches the top! */
    if (y <= 32.0f) {
        float ru = rw_clampf((32.0f - y) * (1.0f / 10.0f) + (float)pop_age * 0.09f, 0.0f, 1.0f);
        if (ru > 0.05f && rw_sinf(ru * RW_PI) > 0.16f) {
            uint8_t rcol = (kind == 2u) ? RW_C_ROSE : RW_C_CYAN;
            rw_ellipse_arc_f(&c, x, 22.8f, 4.5f + 14.5f * ru, 1.1f + 2.6f * ru,
                             0.0f, RW_TAU, rcol, 1, 16);
        }
    }
    if (pop_age > 0u) {
        if (pop_age >= 10u) return;
        float sp = r + (float)pop_age * 1.25f;
        uint8_t col = (kind == 2u) ? ((pop_age < 5u) ? RW_C_ROSE : RW_C_CYAN)
                                   : ((pop_age < 5u) ? RW_C_YELLOW : RW_C_CYAN);
        int rays = (kind >= 1u) ? 8 : 6;
        for (int k = 0; k < rays; k++) {
            float ang = (float)k * (RW_TAU / (float)rays) + 0.35f;
            float dx = rw_cosf(ang), dy = rw_sinf(ang);
            rw_line_f(&c, x + dx * (sp - 1.8f), y + dy * (sp - 1.8f),
                         x + dx * sp, y + dy * sp, col, 1);
        }
        return;
    }
    const int lw = c.thick ? 2 : 1;
    if (kind == 2u) {
        /* Shimmering Pink-Cyan Heart Soap Bubble (jewel-sized ~11 logical px wide)! */
        float sc = r * 0.22f * (1.0f + 0.06f * rw_sinf((float)age * 0.30f));
        static const float hx[10] = {  0.0f, -2.5f, -5.6f, -6.4f, -4.6f,  0.0f,  4.6f,  6.4f,  5.6f,  2.5f };
        static const float hy[10] = { -2.2f, -5.4f, -5.2f, -2.0f,  1.4f,  5.6f,  1.4f, -2.0f, -5.2f, -5.4f };
        float vx[10], vy[10];
        for (int i = 0; i < 10; i++) {
            vx[i] = x + hx[i] * sc;
            vy[i] = y + hy[i] * sc;
        }
        rw_fill_poly_f(&c, vx, vy, 10, 0u);
        rw_stroke_closed_poly_f(&c, vx, vy, 10, RW_C_ROSE, lw);
        rw_fill_circle_f(&c, x - 2.1f * sc, y - 2.2f * sc, 0.72f, RW_C_CYAN);
        return;
    }
    /* Soft-body wobbling glossy / giant iridescent soap bubble */
    float wob = (kind == 1u ? 0.09f : 0.04f) * rw_sinf((float)age * 0.34f);
    float rx = r * (1.0f + wob), ry = r * (0.95f - wob);
    rw_fill_circle_f(&c, x, y, r * 0.90f, 0u);
    rw_ellipse_arc_f(&c, x, y, rx, ry, 0.0f, RW_TAU, RW_C_CYAN, lw, kind == 1u ? 18 : 14);
    if (kind == 1u) {
        /* Giant iridescent rainbow sheen: warm golden upper crescent + soft rose lower sheen! */
        rw_ellipse_arc_f(&c, x, y, rx * 0.64f, ry * 0.64f, 1.08f * RW_PI, 1.48f * RW_PI, RW_C_YELLOW, 1, 6);
        rw_ellipse_arc_f(&c, x, y, rx * 0.68f, ry * 0.68f, 0.12f * RW_PI, 0.45f * RW_PI, RW_C_ROSE, 1, 5);
    } else {
        rw_ellipse_arc_f(&c, x - r * 0.28f, y - r * 0.28f, r * 0.26f, r * 0.22f,
                         0.0f, RW_TAU, RW_C_FOAM, 1, 8);
    }
}

static inline void reef_world_draw_soap_bubble(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                               float x, float y, float r, uint8_t pop_age) {
    reef_world_draw_soap_bubble_ex(dst, w, h, stride, x, y, r, pop_age, 0u, 0u);
}

/* 1.4.8 Direction A1: Classic Bikini Bottom Bamboo-Handle Pink Jellyfish Net!
 * Drawn BEFORE SpongeBob's hand-drawn sprite cel -> true finger/palm occlusion, ZERO character pixel touch! */
static inline void reef_world_draw_sb_jelly_net(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                                float sb_x, int face, uint16_t sprite_id,
                                                unsigned net_phase) {
    float grip_r = 0.0f, grip_y = 0.0f;
    switch (sprite_id) {
        case 302u: grip_r = 52.8f; grip_y = 183.2f; break;
        case 303u: grip_r = 58.8f; grip_y = 179.8f; break;
        case 304u: grip_r = 61.8f; grip_y = 178.5f; break;
        case 103u: grip_r = 59.7f; grip_y = 179.3f; break;
        case 111u: grip_r = 43.8f; grip_y = 186.4f; break;
        case 112u: grip_r = 64.7f; grip_y = 151.1f; break;
        case 113u: grip_r = 64.5f; grip_y = 141.0f; break;
        case 114u: grip_r = 61.9f; grip_y = 133.5f; break;
        case 115u: grip_r = 57.4f; grip_y = 126.8f; break;
        case 116u: grip_r = 57.5f; grip_y = 124.0f; break;
        case 117u: grip_r = 57.5f; grip_y = 119.8f; break;
        case 118u: grip_r = 57.7f; grip_y = 118.9f; break;
        case 119u: grip_r = 52.9f; grip_y = 112.0f; break;
        case 120u: grip_r = 50.9f; grip_y = 103.7f; break;
        case 121u: grip_r = 59.7f; grip_y = 179.3f; break;
        case 122u: grip_r = 52.2f; grip_y = 187.0f; break;
        default:   return;
    }
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float fdir  = (face > 0) ? 1.0f : -1.0f;
    const float sym_x = sb_x + 2.19f;
    const float gx    = sym_x + fdir * grip_r;
    const float gy    = grip_y;
    const int   lw    = c.thick ? 2 : 1;

    /* Dynamic swing elevation angle (always points outward & upward clear of yellow body!) */
    float elev = 0.92f; /* ~53 deg ready pose */
    float bag_lag = 0.45f; /* positive = bag hangs gently down/back; negative = billows UP during fast downward swoop! */
    if (net_phase >= 6u && net_phase <= 9u) {
        elev = 1.15f; /* crouch wind-up */
        bag_lag = 0.55f;
    } else if (net_phase >= 10u && net_phase <= 17u) {
        float u = (float)(net_phase - 10u) * (1.0f / 7.0f);
        elev = rw_mixf(1.20f, 1.06f, u); /* high leap reaching up toward jellyfish! */
        bag_lag = 0.65f;
    } else if (net_phase >= 18u && net_phase <= 23u) {
        float u = (float)(net_phase - 18u) * (1.0f / 5.0f);
        elev = rw_mixf(1.02f, 0.30f, rw_smooth(u)); /* energetic catching swoop downward! */
        bag_lag = -0.82f; /* pink mesh bag billows dramatically upward behind downward swoop! */
    } else if (net_phase >= 24u) {
        float u = rw_clampf((float)(net_phase - 24u) * 0.25f, 0.0f, 1.0f);
        elev = rw_mixf(0.36f, 0.78f, u);
        bag_lag = rw_mixf(-0.25f, 0.42f, u);
    }

    float ux = fdir * rw_cosf(elev);
    float uy = -rw_sinf(elev);
    /* Perpendicular normal pointing "downward/inward" relative to outward-up shaft */
    float px = fdir * rw_sinf(elev);
    float py = rw_cosf(elev);

    /* 1) Bamboo shaft (handle butt 4.6px below palm -> 23.5px forward to hoop collar) */
    float bx = gx - ux * 4.6f, by = gy - uy * 4.6f;
    float nx = gx + ux * 21.0f, ny = gy + uy * 21.0f;
    rw_line_f(&c, bx, by, nx, ny, RW_C_ORANGE, lw);
    rw_fill_circle_f(&c, bx, by, 1.0f, RW_C_YELLOW);
    /* Subtle bamboo joint node ticks along the pole */
    for (int k = 1; k <= 2; k++) {
        float jx = gx + ux * (6.8f * (float)k), jy = gy + uy * (6.8f * (float)k);
        rw_line_f(&c, jx - px * 1.1f, jy - py * 1.1f, jx + px * 1.1f, jy + py * 1.1f, RW_C_YELLOW, 1);
    }

    /* 2) Oval net hoop & billowing pink jellyfish-net mesh pouch */
    const float hr = 6.6f; /* hoop half-span along shaft */
    float hcx = nx + ux * hr, hcy = ny + uy * hr;
    float t0x = nx, t0y = ny;
    float t1x = nx + ux * (hr * 2.0f), t1y = ny + uy * (hr * 2.0f);

    /* Billowing parabolic pink mesh pouch trailing behind the hoop! */
    float bag_dx = -fdir * 3.8f + px * (9.2f * bag_lag);
    float bag_dy = (bag_lag >= 0.0f) ? (9.8f * bag_lag + 3.8f) : (10.8f * bag_lag - 2.6f);
    float tip_x = hcx + bag_dx;
    float tip_y = hcy + bag_dy;

    float pvx[9], pvy[9];
    pvx[0] = t0x; pvy[0] = t0y;
    for (int i = 1; i <= 7; i++) {
        float u = (float)i * (1.0f / 8.0f);
        float mt = 1.0f - u;
        float cx_b = hcx + bag_dx * 1.35f;
        float cy_b = hcy + bag_dy * 1.35f;
        pvx[i] = mt * mt * t0x + 2.0f * mt * u * cx_b + u * u * t1x;
        pvy[i] = mt * mt * t0y + 2.0f * mt * u * cy_b + u * u * t1y;
    }
    pvx[8] = t1x; pvy[8] = t1y;
    rw_fill_poly_f(&c, pvx, pvy, 9, 0u);

    /* Delicate woven mesh cross-ribs inside the pink net bag */
    rw_line_f(&c, rw_mixf(t0x, t1x, 0.34f), rw_mixf(t0y, t1y, 0.34f),
                  rw_mixf(pvx[3], tip_x, 0.58f), rw_mixf(pvy[3], tip_y, 0.58f), RW_C_ROSE, 1);
    rw_line_f(&c, rw_mixf(t0x, t1x, 0.68f), rw_mixf(t0y, t1y, 0.68f),
                  rw_mixf(pvx[5], tip_x, 0.58f), rw_mixf(pvy[5], tip_y, 0.58f), RW_C_ROSE, 1);
    rw_line_f(&c, pvx[2], pvy[2], pvx[6], pvy[6], RW_C_ROSE, 1);
    /* Outer pink mesh pouch contour */
    rw_quad_f(&c, t0x, t0y, hcx + bag_dx * 1.35f, hcy + bag_dy * 1.35f, t1x, t1y, RW_C_ROSE, lw, 10);

    /* 3/4 oval golden-orange net rim hoop */
    float rvx[12], rvy[12];
    for (int i = 0; i < 12; i++) {
        float a = (float)i * (RW_TAU * (1.0f / 12.0f));
        float ca = rw_cosf(a) * hr, sa = rw_sinf(a) * 3.8f;
        rvx[i] = hcx + ux * ca + px * sa;
        rvy[i] = hcy + uy * ca + py * sa;
    }
    rw_stroke_closed_poly_f(&c, rvx, rvy, 12, RW_C_YELLOW, lw);

    /* 3) Dynamic cyan water-swish arc & trailing micro-bubbles during fast overhead swoop! */
    if (net_phase >= 15u && net_phase <= 22u) {
        float a0 = elev + 0.16f;
        float a1 = elev + 0.68f;
        for (int s = 0; s < 2; s++) {
            float sr = (s == 0) ? 29.5f : 24.5f;
            uint8_t scol = (s == 0) ? RW_C_CYAN : RW_C_MARINE;
            float qx = gx + fdir * sr * rw_cosf(a0), qy = gy - sr * rw_sinf(a0);
            for (int i = 1; i <= 5; i++) {
                float aa = rw_mixf(a0, a1, (float)i * 0.2f);
                float nx_s = gx + fdir * sr * rw_cosf(aa), ny_s = gy - sr * rw_sinf(aa);
                rw_line_f(&c, qx, qy, nx_s, ny_s, scol, 1);
                qx = nx_s; qy = ny_s;
            }
        }
        float ba = elev + 0.45f;
        rw_ellipse_arc_f(&c, gx + fdir * 31.0f * rw_cosf(ba), gy - 31.0f * rw_sinf(ba),
                         1.3f, 1.3f, 0.0f, RW_TAU, RW_C_CYAN, 1, 6);
    }
}

/* 1.4.8 Direction A2: Plankton's Floating Krabby Patty Secret Formula Hologram Blueprint!
 * Floats cleanly in open water 7+ logical px in front of Plankton's rubbing hands (ZERO character pixel touch!),
 * scans the miniature Secret Formula bottle, and short-circuit shatters into glitch sparks when interrupted! */
static inline void reef_world_draw_pk_holo(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                           float pk_x, int pk_face,
                                           bool scheme_active, unsigned clip_tick,
                                           uint8_t burst_age, float burst_x, float burst_y,
                                           unsigned anim_tick) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    /* Mode B: Interrupted Short-Circuit Glitch Shatter ("滋啦！" 碎成像素星点收起)! */
    if (burst_age > 0u) {
        if (burst_age >= 15u) return;
        float u = (float)burst_age * (1.0f / 14.0f);
        if (burst_age <= 5u) {
            /* Jagged glitch-tear horizontal hologram slices + crackling zig-zag electric sparks */
            for (int k = -1; k <= 1; k++) {
                float off = ((k + (int)burst_age) & 1) ? 5.5f : -5.2f;
                float sy = burst_y + (float)k * 6.2f;
                uint8_t gc = (k == 0) ? RW_C_YELLOW : RW_C_CYAN;
                rw_line_f(&c, burst_x - 8.5f + off, sy, burst_x + 8.5f + off, sy, gc, 1);
            }
            for (int s = 0; s < 4; s++) {
                float ang = (float)s * (RW_HALF_PI) + 0.42f + (float)burst_age * 0.25f;
                float ca = rw_cosf(ang), sa = rw_sinf(ang);
                float mx = burst_x + ca * 5.8f - sa * 2.2f, my = burst_y + sa * 5.8f + ca * 2.2f;
                float ex = burst_x + ca * 11.5f, ey = burst_y + sa * 11.5f;
                rw_line_f(&c, burst_x + ca * 2.2f, burst_y + sa * 2.2f, mx, my, RW_C_YELLOW, 1);
                rw_line_f(&c, mx, my, ex, ey, RW_C_CYAN, 1);
            }
        }
        /* 8 scattering holographic pixel fragments fizzling into the water */
        for (int k = 0; k < 8; k++) {
            float ang = (float)k * (RW_TAU * 0.125f) + 0.24f;
            float dist = 3.5f + (15.5f + (float)(k % 3) * 3.2f) * (1.0f - (1.0f - u) * (1.0f - u));
            float fx = burst_x + rw_cosf(ang) * dist;
            float fy = burst_y + rw_sinf(ang) * dist * 0.86f - u * 4.0f;
            uint8_t pc = (k % 3 == 0) ? RW_C_YELLOW : ((k & 1) ? RW_C_GREEN : RW_C_CYAN);
            if (burst_age <= 9u) {
                rw_fill_circle_f(&c, fx, fy, 0.95f * (1.0f - 0.5f * u), pc);
            } else if (((k + (int)burst_age) & 1) == 0) {
                rw_px(&c, rw_roundi(fx * c.sx), rw_roundi(fy * c.sy), pc);
            }
        }
        return;
    }

    /* Mode A: Live Floating Secret Formula Hologram Blueprint during PCLIP_SCHEME */
    if (!scheme_active || clip_tick < 4u || clip_tick > 53u) return;
    float open_u = 1.0f;
    if (clip_tick <= 9u) {
        open_u = (float)(clip_tick - 3u) * (1.0f / 6.0f);
    } else if (clip_tick >= 46u) {
        open_u = (float)(54u - clip_tick) * (1.0f / 8.0f);
    }
    const float fdir = (pk_face > 0) ? 1.0f : -1.0f;
    /* If Plankton is right next to a glass edge, project cleanly toward open tank center */
    const float pdir = (pk_x + fdir * 52.0f > 282.0f || pk_x + fdir * 52.0f < 18.0f) ? -fdir : fdir;
    const float ex = pk_x + pdir * 23.8f;
    const float ey = 180.0f;
    const float hx = rw_clampf(pk_x + pdir * 41.0f, 26.0f, 274.0f);
    const float hy = 160.5f + 1.3f * rw_sinf((float)anim_tick * 0.20f);
    const float hw = 9.4f * (clip_tick >= 49u ? open_u * 1.3f : 1.0f);
    const float hh = 12.2f * rw_smooth(open_u);
    if (hh < 1.2f) {
        rw_line_f(&c, hx - 5.5f * open_u, hy, hx + 5.5f * open_u, hy, RW_C_CYAN, 1);
        return;
    }

    /* 1) Subtle twin cyan projection rays from open water in front of Plankton's hands */
    uint8_t ray_c = (anim_tick & 2u) ? RW_C_MID : RW_C_DEEP;
    rw_line_f(&c, ex, ey, hx - pdir * (hw * 0.85f), hy - hh * 0.75f, ray_c, 1);
    rw_line_f(&c, ex, ey, hx - pdir * (hw * 0.85f), hy + hh * 0.85f, ray_c, 1);

    /* 2) Translucent #000 hologram card + neon-green sci-fi corner brackets */
    float bx[4] = { hx - hw, hx + hw, hx + hw, hx - hw };
    float by[4] = { hy - hh, hy - hh, hy + hh, hy + hh };
    rw_fill_poly_f(&c, bx, by, 4, 0u);
    rw_stroke_closed_poly_f(&c, bx, by, 4, RW_C_DEEP, 1);

    const float brk = rw_minf(3.3f, hh * 0.45f);
    const int lw = c.thick ? 2 : 1;
    /* Top-left, top-right, bottom-left, bottom-right L-brackets */
    rw_line_f(&c, hx - hw, hy - hh, hx - hw + brk, hy - hh, RW_C_GREEN, lw);
    rw_line_f(&c, hx - hw, hy - hh, hx - hw, hy - hh + brk, RW_C_GREEN, lw);
    rw_line_f(&c, hx + hw, hy - hh, hx + hw - brk, hy - hh, RW_C_GREEN, lw);
    rw_line_f(&c, hx + hw, hy - hh, hx + hw, hy - hh + brk, RW_C_GREEN, lw);
    rw_line_f(&c, hx - hw, hy + hh, hx - hw + brk, hy + hh, RW_C_GREEN, lw);
    rw_line_f(&c, hx - hw, hy + hh, hx - hw, hy + hh - brk, RW_C_GREEN, lw);
    rw_line_f(&c, hx + hw, hy + hh, hx + hw - brk, hy + hh, RW_C_GREEN, lw);
    rw_line_f(&c, hx + hw, hy + hh, hx + hw, hy + hh - brk, RW_C_GREEN, lw);

    /* 3) Miniature Krabby Patty Secret Formula Bottle + Golden Scroll + Sweeping Scanline! */
    if (open_u >= 0.58f) {
        /* Top hologram schematic title ticks */
        rw_line_f(&c, hx - 5.6f, hy - 9.0f, hx - 1.2f, hy - 9.0f, RW_C_GREEN, 1);
        rw_line_f(&c, hx + 1.0f, hy - 9.0f, hx + 4.8f, hy - 9.0f, RW_C_MARINE, 1);

        /* Corked glass Secret Formula bottle */
        rw_line_f(&c, hx - 1.5f, hy - 6.4f, hx + 1.5f, hy - 6.4f, RW_C_ORANGE, lw); /* cork */
        rw_line_f(&c, hx - 2.1f, hy - 5.0f, hx + 2.1f, hy - 5.0f, RW_C_CYAN, 1);    /* neck lip */
        float fx[6] = { hx - 1.7f, hx + 1.7f, hx + 3.9f, hx + 3.9f, hx - 3.9f, hx - 3.9f };
        float fy[6] = { hy - 4.8f, hy - 4.8f, hy - 2.4f, hy + 6.8f, hy + 6.8f, hy - 2.4f };
        rw_stroke_closed_poly_f(&c, fx, fy, 6, RW_C_CYAN, 1);

        /* Rolled golden Secret Formula scroll glowing inside the bottle! */
        rw_line_f(&c, hx - 1.6f, hy + 4.6f, hx + 1.7f, hy - 0.8f, RW_C_YELLOW, lw);
        rw_px(&c, rw_roundi(hx * c.sx), rw_roundi((hy + 1.9f) * c.sy), RW_C_RED); /* tiny ribbon seal! */

        /* Live sweeping horizontal laser scanline */
        float scan_y = hy + (hh - 2.4f) * rw_sinf((float)anim_tick * 0.25f);
        rw_line_f(&c, hx - hw + 1.4f, scan_y, hx + hw - 1.4f, scan_y,
                  (anim_tick & 4u) ? RW_C_GREEN : RW_C_CYAN, 1);
    }
}

/* 1.4.8 Direction B: Cozy Corner Nap — Breathing Dream Snot-Bubble + Floating z Z + Causal Pop!
 * Anchored in 100% open water outside the measured sleeping face contour (ZERO character pixel touch!). */
static inline void rw_draw_sleep_z_glyph(const RwCanvas *c, float cx, float cy, float sz, uint8_t col) {
    if (sz < 0.9f) return;
    rw_line_f(c, cx - sz, cy - sz, cx + sz, cy - sz, col, 1);
    rw_line_f(c, cx + sz, cy - sz, cx - sz, cy + sz, col, 1);
    rw_line_f(c, cx - sz, cy + sz, cx + sz, cy + sz, col, 1);
}

static inline void reef_world_draw_sleep_fx(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                            float actor_x, int face, bool is_pk,
                                            uint8_t nap_stage, uint16_t nap_age,
                                            uint8_t pop_age, unsigned anim_tick) {
    if (nap_stage != 2u && pop_age == 0u) return;
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = (w >= 432u)
    };
    const float fdir = (face > 0) ? 1.0f : -1.0f;
    const float sym_x = is_pk ? (actor_x - 0.40f) : (actor_x + 2.19f);
    const float tx = sym_x + fdir * (is_pk ? 19.6f : 35.4f);
    const float ty = is_pk ? 176.2f : 144.6f;

    /* Causal Wake-Up Snot-Bubble Pop ("啪！" 6-droplet cyan/gold burst)! */
    if (pop_age > 0u) {
        if (pop_age >= 10u) return;
        float pcx = tx + fdir * 4.6f, pcy = ty - 2.2f;
        float sp = 2.6f + (float)pop_age * 1.18f;
        uint8_t col = (pop_age <= 4u) ? RW_C_YELLOW : RW_C_CYAN;
        for (int k = 0; k < 6; k++) {
            float ang = (float)k * (RW_TAU * (1.0f / 6.0f)) + 0.28f;
            float dx = rw_cosf(ang), dy = rw_sinf(ang);
            rw_line_f(&c, pcx + dx * (sp - 1.7f), pcy + dy * (sp - 1.7f),
                          pcx + dx * sp, pcy + dy * sp, col, 1);
        }
        return;
    }

    /* 1) Breathing Dream Snot-Bubble (swells on exhale, shrinks on inhale over 44-tick breath cycle!) */
    float breath = 0.5f - 0.5f * rw_cosf((float)nap_age * (RW_TAU * (1.0f / 44.0f)));
    float br = (is_pk ? 2.0f : 2.3f) + (is_pk ? 3.2f : 3.7f) * breath;
    float wob = 0.05f * rw_sinf((float)anim_tick * 0.24f);
    float bcx = tx + fdir * (br * 0.96f + 0.9f);
    float bcy = ty - br * 0.42f;
    int lw = (c.thick && br >= 4.0f) ? 2 : 1;

    rw_fill_circle_f(&c, bcx, bcy, br * 0.88f, 0u);
    rw_px(&c, rw_roundi((tx + fdir * 0.5f) * c.sx), rw_roundi(ty * c.sy), RW_C_MARINE);
    rw_ellipse_arc_f(&c, bcx, bcy, br * (1.0f + wob), br * (0.94f - wob),
                     0.0f, RW_TAU, RW_C_CYAN, lw, 14);
    if (br >= 2.6f) {
        rw_ellipse_arc_f(&c, bcx - fdir * br * 0.26f, bcy - br * 0.28f,
                         br * 0.25f, br * 0.20f, 0.0f, RW_TAU, RW_C_YELLOW, 1, 6);
    }

    /* 2) Gentle Floating 'z · Z' Sleep Glyphs in wide-open water above brow! */
    const float zx0 = sym_x + fdir * (is_pk ? 18.5f : 39.5f);
    const float zy0 = is_pk ? 144.0f : 103.5f;
    for (int z = 0; z < 2; z++) {
        unsigned off = (unsigned)z * 20u;
        if (nap_age < off) continue;
        unsigned z_tick = (nap_age - off) % 40u;
        if (z_tick >= 36u) continue;
        float zu = (float)z_tick * (1.0f / 36.0f);
        float zsc = (1.35f + 1.85f * rw_sinf(zu * RW_PI)) * (z == 1 ? 1.15f : 0.90f);
        float zx = rw_clampf(zx0 + fdir * (9.5f * zu) + 2.0f * rw_sinf(zu * 5.2f + (float)z), 14.0f, 286.0f);
        float zy = zy0 - 25.0f * zu;
        uint8_t zcol = (zu < 0.56f) ? RW_C_CYAN : RW_C_MARINE;
        rw_draw_sleep_z_glyph(&c, zx, zy, zsc, zcol);
    }
}

/* =========================================================================
 * 12. 1.4.8 Symmetric Giant Ocean Wave Boot (50f L->R) & Shutdown (52f R->L)
 *     - Boot (50f / 2.08s): Direct Giant Slanted 3-Ribbon Wave Wall + 26
 *       Swirling Bubbles Sweeping L->R (zero waterdrop delay!) ->
 *       Plankton Stride-In & Sparkle Debut
 *     - SW1 Hold Cue (>= 2s): Surging Right-Edge Wave Crest Ready to Sweep
 *     - Shutdown (52f / 2.17s): Cozy Yawn Farewell -> Mirror Giant 3-Ribbon
 *       Wave Wall + 26 Swirling Bubbles Sweeping R->L Wiping Tank to Black ->
 *       Dissolving Seafoam Sparkles & Smooth Backlight Fade-Out
 * ========================================================================= */

static inline void rw_draw_sparkle_star(RwCanvas *c, float cx, float cy, float arm,
                                        uint8_t col, uint8_t core_col) {
    if (arm < 1.2f) return;
    rw_line_f(c, cx - arm, cy, cx + arm, cy, col, 1);
    rw_line_f(c, cx, cy - arm * 1.12f, cx, cy + arm * 1.12f, col, 1);
    if (arm >= 4.2f) {
        float d = arm * 0.42f;
        rw_line_f(c, cx - d, cy - d, cx + d, cy + d, core_col, 1);
        rw_line_f(c, cx - d, cy + d, cx + d, cy - d, core_col, 1);
    }
    rw_px(c, rw_roundi(cx * c->sx), rw_roundi(cy * c->sy), core_col);
}

static inline float rw_boot_wave_x(float y_log, float base_x, float ph) {
    /* Dramatic forward-curling slanted wave wall sweeping left -> right */
    return base_x
         + (154.0f - y_log) * 0.20f
         + 10.5f * rw_sinf(y_log * 0.042f - ph)
         + 5.0f * rw_sinf(y_log * 0.088f + ph * 0.72f);
}

static inline float rw_shut_wave_x(float y_log, float base_x, float ph) {
    /* Symmetric mirror slanted breaking wave wall sweeping right -> left */
    return base_x
         - (154.0f - y_log) * 0.20f
         + 10.5f * rw_sinf(y_log * 0.042f + ph)
         + 5.0f * rw_sinf(y_log * 0.088f - ph * 0.72f);
}

static inline void rw_mask_right_of_wave(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                         float base_x, float ph, bool is_shutdown) {
    const float inv_sy = 308.0f / (float)h;
    const float sx = (float)w * (1.0f / 300.0f);
    for (unsigned y = 0; y < h; y++) {
        float y_log = ((float)y + 0.5f) * inv_sy;
        float x_log = is_shutdown ? rw_shut_wave_x(y_log, base_x, ph)
                                  : rw_boot_wave_x(y_log, base_x, ph);
        int wx = rw_roundi(x_log * sx);
        if (wx < 0) wx = 0;
        if (wx < (int)w) {
            memset(dst + (size_t)y * stride + (size_t)wx, 0, (size_t)((int)w - wx));
        }
    }
}

/* Shared 3-Ribbon Giant Breaking Wave Wall + 4 Foam Swirls + Spray + 26 Swirling Bubbles
 * dir = +1: L->R boot sweep (ribbons/bubbles trail to the left of crest, spray bursts right)
 * dir = -1: R->L shutdown sweep (ribbons/bubbles trail to the right of crest, spray bursts left)
 */
static inline void rw_draw_giant_wave_wall(RwCanvas *c, float base_x, float ph, int dir) {
    const bool shut = (dir < 0);
    const float trail_sign = shut ? 1.0f : -1.0f;
    const int segs = 38;
    for (int layer = 0; layer < 3; layer++) {
        float lag = (layer == 0) ? 0.0f : (layer == 1 ? 14.0f : 29.0f);
        float bx_l = base_x + trail_sign * lag;
        float ph_l = ph - (float)layer * 0.55f;
        uint8_t col = (layer == 0) ? RW_C_CYAN : (layer == 1 ? RW_C_FOAM : RW_C_MARINE);
        float py = 0.0f;
        float px = shut ? rw_shut_wave_x(py, bx_l, ph_l) : rw_boot_wave_x(py, bx_l, ph_l);
        for (int i = 1; i <= segs; i++) {
            float ny = (308.0f * (float)i) * (1.0f / (float)segs);
            float nx = shut ? rw_shut_wave_x(ny, bx_l, ph_l) : rw_boot_wave_x(ny, bx_l, ph_l);
            if ((px >= -6.0f && px <= 306.0f) || (nx >= -6.0f && nx <= 306.0f)) {
                rw_line_f(c, px, py, nx, ny, col, 1);
            }
            px = nx;
            py = ny;
        }
    }

    static const float curl_y[4] = { 46.0f, 118.0f, 192.0f, 258.0f };
    for (int k = 0; k < 4; k++) {
        float cy = curl_y[k] + 8.0f * rw_sinf(ph * 0.8f + (float)k * 1.8f);
        float x0 = shut ? rw_shut_wave_x(cy, base_x, ph) : rw_boot_wave_x(cy, base_x, ph);
        float cx = x0 + trail_sign * 7.5f;
        if (cx >= 4.0f && cx <= 296.0f) {
            float cr = 8.0f + (float)(k & 1) * 2.4f;
            float spin = shut ? (-ph * 0.4f) : (ph * 0.4f);
            rw_ellipse_arc_f(c, cx, cy, cr, cr * 0.85f, -0.5f + spin, 3.6f + spin,
                             RW_C_CYAN, 1, 12);
            rw_ellipse_arc_f(c, cx + trail_sign * 2.0f, cy, cr * 0.52f, cr * 0.48f,
                             0.2f + spin, 3.3f + spin, RW_C_YELLOW, 1, 8);
        }
        float sx0 = shut ? rw_shut_wave_x(cy - 10.0f, base_x, ph) : rw_boot_wave_x(cy - 10.0f, base_x, ph);
        float sx = sx0 - trail_sign * (8.0f + (float)((k * 7) % 12));
        if (sx >= 6.0f && sx <= 294.0f) {
            rw_ellipse_arc_f(c, sx, cy - 10.0f, 2.0f, 2.0f, 0.0f, RW_TAU, RW_C_CYAN, 1, 8);
            rw_px(c, rw_roundi((sx - trail_sign * 7.0f) * c->sx),
                     rw_roundi((cy - 13.0f) * c->sy), RW_C_YELLOW);
        }
    }

    for (int k = 0; k < 26; k++) {
        float by = 22.0f + (float)((k * 43 + 11) % 258)
                 + 5.5f * rw_sinf(ph * 0.9f + (float)k * 1.3f);
        float lag = 4.0f + (float)((k * 23 + 7) % 58);
        float x0 = shut ? rw_shut_wave_x(by, base_x, ph) : rw_boot_wave_x(by, base_x, ph);
        float bx = x0 + trail_sign * lag;
        if (bx < 5.0f || bx > 295.0f) continue;
        float br = 1.6f + (float)(k % 4) * 1.05f;
        uint8_t col = (k % 5 == 0) ? RW_C_YELLOW : ((k & 1) ? RW_C_CYAN : RW_C_FOAM);
        rw_ellipse_arc_f(c, bx, by, br, br * 0.94f, 0.0f, RW_TAU, col, 1, br > 3.2f ? 12 : 8);
        if (br >= 3.4f) {
            rw_px(c, rw_roundi((bx - 1.1f) * c->sx), rw_roundi((by - 1.1f) * c->sy), RW_C_YELLOW);
        }
    }
}

/* SW1 >= 2 s Hold Cue: Surging Luminous Wave Crest Gathering Along Right Edge Ready to Sweep! */
static inline void reef_world_draw_hold_wave_cue(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                                 unsigned anim_tick) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = false
    };
    float ph = (float)anim_tick * 0.36f;
    float base_x = 284.0f + 5.0f * rw_sinf((float)anim_tick * 0.28f);
    rw_mask_right_of_wave(dst, w, h, stride, base_x, ph, true);
    rw_draw_giant_wave_wall(&c, base_x, ph, -1);
}

/* Direct Giant Wave Boot Spectacle (50 frames @ 24 FPS = 2.08s, L -> R, no waterdrop prologue!) */
static inline void reef_world_draw_boot_fx(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                           unsigned f, float pk_x) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = false
    };

    /* Act 1 (f=0..27): Giant Slanted Ocean Wave Wall Immediately Sweeping L -> R! */
    if (f <= 27u) {
        float u = (float)f * (1.0f / 27.0f);
        float e = u * u * (3.0f - 2.0f * u);
        float base_x = -18.0f + 382.0f * e;
        float ph = (float)f * 0.34f;

        rw_mask_right_of_wave(dst, w, h, stride, base_x, ph, false);
        rw_draw_giant_wave_wall(&c, base_x, ph, +1);
        return;
    }

    /* Act 2 (f=28..38): Lingering effervescent fizz bubbles floating happily to surface */
    if (f <= 38u) {
        static const float rx[12] = {
            34.0f, 62.0f, 88.0f, 118.0f, 144.0f, 174.0f,
            198.0f, 224.0f, 248.0f, 270.0f, 104.0f, 212.0f
        };
        float u = (float)(f - 28u) * (1.0f / 10.0f);
        float inv = 1.0f - u;
        for (int k = 0; k < 12; k++) {
            float by = 72.0f + (float)((k * 29) % 120) - u * 78.0f;
            if (by < 26.0f) continue;
            float bx = rx[k] + 3.6f * rw_sinf((float)f * 0.35f + (float)k * 1.4f);
            float br = (1.5f + (float)(k % 3) * 0.85f) * (0.45f + 0.55f * inv);
            rw_ellipse_arc_f(&c, bx, by, br, br, 0.0f, RW_TAU,
                             (k % 3 == 0) ? RW_C_FOAM : RW_C_CYAN, 1, 8);
        }
    }

    /* Act 3 (f=36..48): Sparkling debut stars framing Plankton as he greets the viewer! */
    if (f >= 36u && f <= 48u) {
        float su = (float)(f - 36u) * (1.0f / 12.0f);
        float env = rw_sinf(su * RW_PI);
        float arm = 7.2f * env;
        if (arm > 1.3f) {
            rw_draw_sparkle_star(&c, pk_x - 30.0f, 134.0f - su * 6.0f, arm, RW_C_YELLOW, RW_C_CYAN);
            rw_draw_sparkle_star(&c, pk_x + 32.0f, 126.0f - su * 8.0f, arm * 0.88f, RW_C_CYAN, RW_C_YELLOW);
        }
    }
}

/* Mirror Giant Wave Shutdown Spectacle (52 frames @ 24 FPS = 2.17s, R -> L):
 *   f =  0..10 (100% DC): Cozy goodbye yawn + right-edge giant wave surges into position
 *   f = 11..37 (100% DC): Giant 3-ribbon breaking wave wall + 26 swirling bubbles sweeps R -> L,
 *                         cleanly wiping the entire aquarium to pure holographic black!
 *   f = 38..51 (Dim out): Last shimmering cyan/yellow seafoam bubbles & stars drift and vanish into black
 */
static inline void reef_world_draw_shutdown_fx(uint8_t *dst, unsigned w, unsigned h, unsigned stride,
                                               unsigned f, bool wave_pre_armed) {
    RwCanvas c = {
        .dst = dst, .w = (int)w, .h = (int)h, .stride = (int)stride,
        .sx = (float)w * (1.0f / 300.0f), .sy = (float)h * (1.0f / 308.0f),
        .thick = false
    };
    float ph = (float)f * 0.36f;

    /* Act 1 (f=0..10): Wave builds at right edge while characters yawn goodbye */
    if (f <= 10u) {
        float u = (float)f * (1.0f / 10.0f);
        float e = rw_smooth(u);
        float start_x = wave_pre_armed ? 284.0f : 332.0f;
        float base_x = rw_mixf(start_x, 282.0f, e);
        rw_mask_right_of_wave(dst, w, h, stride, base_x, ph, true);
        rw_draw_giant_wave_wall(&c, base_x, ph, -1);
        return;
    }

    /* Act 2 (f=11..39): Giant Slanted Ocean Wave Wall Sweeps Boldly R -> L Clearing Tank! */
    if (f <= 39u) {
        float u = (float)(f - 11u) * (1.0f / 28.0f);
        float e = u * u * (3.0f - 2.0f * u);
        float base_x = 282.0f - 366.0f * e; /* 282 -> -84 (smooth continuous exit off left edge) */
        rw_mask_right_of_wave(dst, w, h, stride, base_x, ph, true);
        rw_draw_giant_wave_wall(&c, base_x, ph, -1);

        /* Seamlessly peel off lingering wake bubbles behind the exiting wave (f=32..39) */
        if (f >= 32u) {
            float wu = (float)(f - 32u) * (1.0f / 17.0f);
            float inv = 1.0f - wu;
            static const float fx[10] = { 28.0f, 52.0f, 76.0f, 102.0f, 134.0f, 44.0f, 68.0f, 92.0f, 120.0f, 152.0f };
            static const float fy[10] = { 62.0f, 128.0f, 196.0f, 94.0f, 166.0f, 234.0f, 78.0f, 152.0f, 220.0f, 118.0f };
            for (int k = 0; k < 10; k++) {
                float bx = fx[k] - wu * 20.0f + 3.0f * rw_sinf(ph + (float)k);
                float by = fy[k] - wu * 24.0f;
                if (bx > base_x + 42.0f && bx >= 6.0f && by >= 12.0f) {
                    float br = (1.8f + (float)(k % 3) * 0.9f) * inv;
                    if (br >= 0.85f) {
                        rw_ellipse_arc_f(&c, bx, by, br, br, 0.0f, RW_TAU,
                                         (k % 3 == 0) ? RW_C_FOAM : RW_C_CYAN, 1, 8);
                    }
                }
            }
        }
        return;
    }

    /* Act 3 (f=40..51): Pure black night -> same wake foam bubbles & glints continuously dissolve out */
    for (unsigned y = 0; y < h; y++) memset(dst + (size_t)y * stride, 0, w);
    if (f <= 49u) {
        float wu = (float)(f - 32u) * (1.0f / 17.0f);
        float inv = 1.0f - wu;
        static const float fx[10] = { 28.0f, 52.0f, 76.0f, 102.0f, 134.0f, 44.0f, 68.0f, 92.0f, 120.0f, 152.0f };
        static const float fy[10] = { 62.0f, 128.0f, 196.0f, 94.0f, 166.0f, 234.0f, 78.0f, 152.0f, 220.0f, 118.0f };
        for (int k = 0; k < 10; k++) {
            float bx = fx[k] - wu * 20.0f + 3.0f * rw_sinf(ph + (float)k);
            float by = fy[k] - wu * 24.0f;
            float br = (1.8f + (float)(k % 3) * 0.9f) * inv;
            if (br >= 0.85f && bx >= 6.0f && by >= 12.0f) {
                rw_ellipse_arc_f(&c, bx, by, br, br, 0.0f, RW_TAU,
                                 (k % 3 == 0) ? RW_C_FOAM : RW_C_CYAN, 1, 8);
            }
        }
        float su = (float)(f - 40u) * (1.0f / 9.0f);
        float arm = 5.4f * (1.0f - su);
        if (arm >= 1.3f) {
            rw_draw_sparkle_star(&c, 58.0f - su * 10.0f, 106.0f, arm, RW_C_CYAN, RW_C_YELLOW);
            rw_draw_sparkle_star(&c, 96.0f - su * 10.0f, 182.0f, arm * 0.85f, RW_C_YELLOW, RW_C_CYAN);
            rw_draw_sparkle_star(&c, 132.0f - su * 8.0f, 138.0f, arm * 0.72f, RW_C_FOAM, RW_C_CYAN);
        }
    }
}
