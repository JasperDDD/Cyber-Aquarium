#pragma once
#include <stdint.h>

// RGB565 in host byte order. White marker in the top-left corner shows rotation.
static inline uint16_t bench_pixel(unsigned x, unsigned y, unsigned side, unsigned mode)
{
    static const uint16_t solid[] = {0xf800, 0x07e0, 0x001f, 0xffff, 0};
    static const uint16_t bars[] = {0xffff, 0xffe0, 0x07ff, 0x07e0, 0xf81f, 0xf800, 0x001f, 0};
    if (mode % 6) return solid[mode % 6 - 1];
    if (x < 3 || y < 3 || x >= side - 3 || y >= side - 3) return 0x8410;
    if (x < 26 && y < 26) return (x < 7 || y < 7 || x > 21 || y > 21) ? 0 : 0xffff;
    return bars[x * 8 / side];
}
