#include "graphics.h"
#include <math.h>
#include <string.h>

#if defined(ESP_PLATFORM)
extern const uint16_t atlas[] asm("_binary_art_bin_start");
#else
static uint16_t atlas[276480];
#endif
const uint16_t *art_data(void) { return atlas; }
#define RGB(r, g, b) (((r) >> 3) << 11 | ((g) >> 2) << 5 | ((b) >> 3))
typedef struct {
    uint16_t *px;
    int n;
    const TankProjection *projection;
} Canvas;
static void dot(Canvas a, int x, int y, uint16_t c) {
    if ((unsigned)x >= (unsigned)a.n || (unsigned)y >= (unsigned)a.n)
        return;
    if (a.projection) {
        x = a.projection->column[x];
        y = a.projection->row[y];
        if (x < 0 || y < 0) return;
    }
    a.px[y * a.n + x] = c;
}
static void disk(Canvas a, int x, int y, int r, uint16_t c) {
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r)
                dot(a, x + i, y + j, c);
}
static void line(Canvas a, int x, int y, int xx, int yy, uint16_t c) {
    int dx = xx - x, dy = yy - y;
    int n = __builtin_abs(dx) + __builtin_abs(dy);
    for (int i = 0; i <= n; i++)
        dot(a, x + dx * i / (n ? n : 1), y + dy * i / (n ? n : 1), c);
}
static void ellipse(Canvas a, int x, int y, int w, int h, uint16_t c) {
    for (int i = -w; i <= w; i++) {
        int j = (int)(h * sqrtf(1 - (float)(i * i) / (w * w)) + .5f);
        dot(a, x + i, y + j, c);
        dot(a, x + i, y - j, c);
    }
}
static void pellet(Canvas a, int x, int y, int r) {
    disk(a, x, y, r + 1, RGB(119, 55, 25));
    disk(a, x, y, r, RGB(247, 136, 44));
    disk(a, x - 1, y - 1, r * 2 / 3, RGB(255, 202, 83));
    disk(a, x - r / 3, y - r / 2, r / 4, RGB(255, 246, 168));
}
static void sprite(Canvas a, const Fish *f, int k) {
    const uint16_t *tex = atlas + 480 * 480 + k * 128 * 72;
    float scale = .78f - .073f * k;
    float sy = scale * (1 + .04f * sinf(f->phase * 2));
    float sx = scale * (.38f + .62f * fabsf(f->yaw)) * (f->yaw >= 0 ? 1.f : -1.f);
    float tilt = f->pitch * .9f, co = cosf(tilt), si = sinf(tilt);
    float flip = f->yaw >= 0 ? 1 : -1;
    float cx = f->x, cy = f->y;
    int radius = 96 * scale + 3;
    float bend[128];
    for (int u = 0; u < 128; u++) {
        float t = clamp((65 - u) / 65.f, 0, 1);
        bend[u] = t * t * 12.f * sinf(f->phase * 1.6f - 2 * t) + 1.2f * sinf(f->phase);
    }
    float du = co / sx, dv = -si * flip / sy;
    for (int y = (int)cy - radius; y <= cy + radius; y++) {
        float u = 72 + (co * (-radius) + si * flip * (y - cy)) / sx;
        float v = 36 + (si * flip * radius + co * (y - cy)) / sy;
        for (int x = (int)cx - radius; x <= cx + radius; x++, u += du, v += dv) {
            if (u < 0 || u >= 128)
                continue;
            int q = (int)(v - bend[(int)u]);
            if ((unsigned)q >= 72)
                continue;
            uint16_t c = tex[128 * q + (int)u];
            if (c)
                dot(a, x, y, c);
        }
    }
    if (f->bite > 0) {
        int x = cx + 48 * sx * co, y = cy + 48 * scale * si;
        ellipse(a, x, y, 3 + (int)(f->bite * 27), 3, RGB(223, 255, 222));
    }
}
static void draw_world(const World *w, Canvas a) {
    float t = w->t;
    for (int i = 1; i <= 53; i++) {
        float v = t * (13 + i % 7 * 2) + i * 73;
        int y = 430 - (int)v % 405;
        int x = (i * 137) % 454 + 11 + (int)(5 * sinf(t * 1.3f + i));
        int r = 1 + i % 4;
        if (i % 3 == 0) {
            ellipse(a, x, y, r, r, RGB(67, 158, 174));
            dot(a, x - 1, y - r + 1, RGB(190, 240, 233));
        } else
            dot(a, x, y, RGB(135, 198, 186));
    }
    for (int i = 0; i < 21; i++) {
        int x = 23 * i + 7 * sinf(i + t * 1.3f), y = 7 + (i * 7) % 19 + 2 * sinf(i + t * 2);
        line(a, x, y, x + 13, y + 1, RGB(125, 227, 218));
    }
    for (int i = 0; i < RINGS; i++) {
        const Ring *r = &w->wave[i];
        if (r->age >= .75f)
            continue;
        int radius = 6 + 95 * r->age;
        uint16_t c = r->age < .34f ? RGB(224, 255, 229) : RGB(93, 222, 211);
        ellipse(a, r->x, 27, radius, radius / 5, c);
        if (r->age < .36f)
            for (int j = -3; j <= 3; j++) {
                float v = r->age * 3;
                disk(a, r->x + v * j * 14, 27 - 4 * v * (1 - v) * (15 + 3 * __builtin_abs(j)), 2, c);
            }
    }
    for (int i = 0; i < SLOTS; i++) {
        const Grain *g = &w->food[i];
        if (g->used && g->wet)
            pellet(a, g->x, g->y, 4);
    }
    for (int i = FISH - 1; i >= 0; i--)
        sprite(a, &w->fish[i], i);
}
void render_tank(const World *w, uint16_t *frame) {
    memcpy(frame, atlas, 480 * 480 * 2);
    draw_world(w, (Canvas){frame, 480, NULL});
}
void render_projected_tank(const World *w, uint16_t *frame, int lens, TankProjection *p) {
    if (lens != 50 && lens != 60) {
        render_tank(w, frame);
        return;
    }
    if (lens != p->lens) {
        p->lens = lens;
        p->width = lens == 50 ? 300 : 366;
        p->height = lens == 50 ? 308 : 376;
        // Use exactly the samples from project_tank, without building the full scene.
        memset(p->column, -1, sizeof(p->column));
        memset(p->row, -1, sizeof(p->row));
        for (int x = 0; x < p->width; ++x)
            p->column[x * 480 / p->width] = (480 - p->width) / 2 + x;
        for (int y = 0; y < p->height; ++y) {
            int sy = y * 480 / p->height;
            p->row[sy] = (480 - p->height) / 2 + y;
            for (int x = 0; x < p->width; ++x)
                p->background[y * p->width + x] = atlas[sy * 480 + x * 480 / p->width];
        }
    }
    for (int y = 0; y < p->height; ++y)
        memcpy(frame + (y + (480 - p->height) / 2) * 480 + (480 - p->width) / 2,
               p->background + y * p->width, p->width * sizeof(*frame));
    draw_world(w, (Canvas){frame, 480, p});
}
void project_tank(const uint16_t *scene, uint16_t *frame, int lens) {
    int width = lens == 50 ? 300 : lens == 60 ? 366 : 480;
    int height = lens == 50 ? 308 : lens == 60 ? 376 : 480;
    if (width == 480) {
        memcpy(frame, scene, 480 * 480 * 2);
        return;
    }
    int lut[366];
    for (int x = 0; x < width; x++)
        lut[x] = x * 480 / width;
    for (int y = 0; y < height; y++) {
        const uint16_t *src = scene + y * 480 / height * 480;
        uint16_t *dest = frame + ((480 - height) / 2 + y) * 480 + (480 - width) / 2;
        for (int i = 0; i < width; i++)
            dest[i] = src[lut[i]];
    }
}
int16_t splash_pcm(unsigned sample) {
    if (sample >= 2880)
        return 0;
    float t = sample / 16000.f;
    float v = 1 - t / .18f;
    return (int16_t)(v * v * (900 * sinf(t * (2240 + 13000 * t)) + 530 * sinf(t * (4730 + 9500 * t))));
}
