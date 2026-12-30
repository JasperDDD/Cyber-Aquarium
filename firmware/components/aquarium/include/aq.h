#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    FISH = 5,
    SLOTS = 48,
    RINGS = 8,
    PORTION = 2
};

typedef struct {
    float x, y, vx, vy, dest_x, dest_y, phase, yaw, pitch, bite, rest;
    int focus;
} Fish;
typedef struct {
    float x, y, vx, vy, age;
    uint32_t at;
    bool used, wet;
} Grain;
typedef struct {
    float x, age;
} Ring;
typedef struct {
    Fish fish[FISH];
    Grain food[SLOTS];
    Ring wave[RINGS];
    uint32_t rng, accepted, landed, eaten, sunk, splashes;
    float t;
} World;
static inline int32_t delta(uint32_t newer, uint32_t older) { return (int32_t)(newer - older); }
static inline float clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void world_init(World *, uint32_t);
bool world_reserve(World *, uint32_t hit);
void world_step(World *, uint32_t now);
