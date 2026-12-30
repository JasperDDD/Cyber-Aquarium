#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Drawing only, never called from an LCD ISR. The supplied address line is
// optional and shown during the initial still only.
typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t color[16], x[301], y[309];
    unsigned frames, lens, width, height, action, delay;
    bool mirror;
} ReefPlayer;

bool reef_init(ReefPlayer *p, const uint8_t *data, size_t size);
void reef_choose(ReefPlayer *p, uint32_t random);
bool reef_draw(ReefPlayer *p, uint16_t *frame, unsigned lens, uint32_t elapsed,
               const char *address);

