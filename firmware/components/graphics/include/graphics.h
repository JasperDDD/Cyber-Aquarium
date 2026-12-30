#pragma once
#include "aq.h"

void render_tank(const World *, uint16_t *frame);
int16_t splash_pcm(unsigned sample);
const uint16_t *art_data(void);
void project_tank(const uint16_t *, uint16_t *, int lens);
// Cache the projected static background. Supply storage for 366 * 376 pixels.
typedef struct {
    uint16_t *background;
    int lens, width, height;
    int16_t column[480], row[480];
} TankProjection;
void render_projected_tank(const World *, uint16_t *frame, int lens, TankProjection *);
