#include "aq.h"
#include <math.h>

static float random01(World *w) {
    uint32_t x = w->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    w->rng = x;
    return (x >> 8) * (1.f / 16777216.f);
}
static float distance2(float x, float y) { return x * x + y * y; }
static void wander(World *w, Fish *f) {
    f->dest_x = 56 + 368 * random01(w);
    f->dest_y = 78 + 283 * random01(w);
}
void world_init(World *w, uint32_t seed) {
    *w = (World){.rng = seed ? seed : 1};
    for (int i = 0; i < FISH; i++) {
        Fish *f = w->fish + i;
        f->x = 80 + random01(w) * 320;
        f->y = 86 + 63 * i;
        f->yaw = (i & 1) ? -1 : 1;
        f->vx = f->yaw * (26 + i * 3);
        f->phase = random01(w) * 6.28f;
        f->focus = -1;
        wander(w, f);
    }
    for (int i = 0; i < RINGS; i++)
        w->wave[i].age = 2;
}
bool world_reserve(World *w, uint32_t at) {
    int slots[PORTION], n = 0;
    for (int i = 0; i < SLOTS && n < PORTION; i++)
        if (!w->food[i].used)
            slots[n++] = i;
    if (n < PORTION)
        return false;
    float entry = 214 + 52 * random01(w);
    for (int i = 0; i < PORTION; i++) {
        w->food[slots[i]] = (Grain){.x = entry + (i ? 6 : -6),
                                    .y = 28,
                                    .vx = (i ? 1 : -1) * (35 + random01(w) * 36),
                                    .vy = 51 + random01(w) * 42,
                                    .used = true,
                                    .at = at};
    }
    w->accepted += PORTION;
    return true;
}
static void swim(World *w, int i) {
    Fish *f = w->fish + i;
    const float dt = 1.f / 60;
    if (f->rest > 0)
        f->rest -= dt;
    if (f->bite > 0)
        f->bite -= dt;
    int target = -1;
    float best = 1e6f;
    for (int k = 0; k < SLOTS && f->rest <= 0; k++) {
        Grain *g = w->food + k;
        if (!g->used || !g->wet)
            continue;
        float dx = g->x - f->x, dy = g->y - f->y;
        float d2 = distance2(dx, dy);
        if (d2 > 345 * 345)
            continue;
        float cost = d2 * (dx * f->yaw < 0 ? 1.34f : 1.f) * (k == f->focus ? .68f : 1.f);
        for (int j = 0; j < FISH; j++)
            if (j != i && w->fish[j].focus == k)
                cost += 2400;
        if (cost < best) {
            best = cost;
            target = k;
        }
    }
    if (f->focus >= 0 && target < 0)
        wander(w, f);
    f->focus = target;
    if (distance2(f->x - f->dest_x, f->y - f->dest_y) < 34 * 34)
        wander(w, f);
    float dx = f->dest_x - f->x, dy = f->dest_y - f->y;
    float maxv = 34 + 4 * i;
    if (target >= 0) {
        Grain *g = w->food + target;
        dx = g->x - f->x;
        dy = g->y - f->y;
        maxv = 108 + 8 * i;
        // Mouth follows body heading. Claim at most one pellet per bite.
        float mouth = (30.f - 3.4f * i);
        float mx = dx - mouth * f->yaw, my = dy - mouth * f->pitch;
        if (distance2(mx, my) < 14 * 14 || distance2(dx, dy) < 10 * 10) {
            g->used = false;
            w->eaten++;
            f->bite = .18f;
            f->rest = .48f;
            f->focus = -1;
            wander(w, f);
        }
    }
    float d = sqrtf(dx * dx + dy * dy) + .01f;
    float vx = dx / d * maxv, vy = dy / d * maxv + 5 * sinf(w->t * 2 + i);
    for (int j = 0; j < FISH; j++)
        if (j != i) {
            float xx = f->x - w->fish[j].x, yy = (f->y - w->fish[j].y) * 1.6f;
            float r2 = distance2(xx, yy);
            if (r2 < 64 * 64) {
                float s = (1.f - r2 / 4096.f) * (target < 0 ? 1.8f : .7f);
                vx += xx * s;
                vy += yy * s;
            }
        }
    float accel = (target < 0 ? 105.f : 410.f) * dt;
    f->vx += clamp((vx - f->vx) * .14f, -accel, accel);
    f->vy += clamp((vy - f->vy) * .13f, -accel, accel);
    f->x = clamp(f->x + f->vx * dt, 35, 445);
    f->y = clamp(f->y + f->vy * dt, 33, 402);
    if (f->vx > 5 || f->vx < -5) {
        float side = f->vx > 0 ? 1 : -1;
        f->yaw += clamp(side - f->yaw, -.105f, .105f);
    }
    f->pitch += .14f * (clamp(f->vy / maxv, -.76f, .76f) - f->pitch);
    f->phase += dt * (6.f + .085f * (fabsf(f->vx) + fabsf(f->vy)));
    if (f->phase > 6.283185f)
        f->phase -= 6.283185f;
}
void world_step(World *w, uint32_t now) {
    w->t += 1.f / 60;
    if (w->t >= 3600)
        w->t -= 3600;
    for (int i = 0; i < RINGS; i++)
        if (w->wave[i].age < 2)
            w->wave[i].age += 1.f / 60;
    for (int i = 0; i < SLOTS; i++) {
        Grain *g = w->food + i;
        if (!g->used || delta(now, g->at) < 0)
            continue;
        if (!g->wet) {
            if (w->landed % PORTION == 0) {
                w->wave[w->splashes % RINGS] = (Ring){g->x, 0};
                w->splashes++;
            }
            w->landed++;
            g->wet = true;
        }
        g->age += 1.f / 60;
        g->vx *= .978f;
        g->vy += .039f * (27 - g->vy);
        g->x = clamp(g->x + (g->vx + 7 * sinf(w->t * 2 + i)) / 60, 30, 450);
        g->y += g->vy / 60;
        if (g->age > 12 || g->y >= 398) {
            g->used = false;
            w->sunk++;
        }
    }
    for (int i = 0; i < FISH; i++)
        swim(w, i);
}
