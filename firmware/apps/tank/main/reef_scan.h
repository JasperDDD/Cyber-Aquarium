#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#ifdef AQUARIUM_LOCAL_OTA
#include "duo/reef.h"
#else
// Legacy AQR1 export and host tests.
#include "reef.h"
#endif

// x[8:0], length-1[11:9], colour[15:12]. Both lists live in internal RAM.
// Only the task reads the scratch image and ROM artwork.
enum { REEF_RUNS = 14336 };
typedef struct {
    uint16_t first[481], color[16], spans[REEF_RUNS];
} ReefScan;

bool reef_pack(ReefScan *scan, const ReefPlayer *p, const uint16_t *frame, bool bold);
#ifdef AQUARIUM_LOCAL_OTA
bool reef_pack_idx(ReefScan *scan, const ReefPlayer *p, const uint8_t *idx480, bool bold);
#endif

// Must inline into the IRAM callback. No external reads, no unbounded walk
// through earlier scan lines, and no division or heap work per span.
static inline __attribute__((always_inline))
void reef_lines(uint16_t *out, const ReefScan *scan, unsigned first, unsigned rows) {
    memset(out, 0, rows*480*sizeof(*out));
    if (!scan) return;
    unsigned i=scan->first[first];
    for (unsigned y=first; y<first+rows; y++,out+=480) {
        const unsigned end=scan->first[y+1];
        while (i<end) {
            unsigned span=scan->spans[i++];
            unsigned x=span&511, length=1+((span>>9)&7);
            uint16_t c=scan->color[span>>12];
            do out[x++]=c; while (--length);
        }
    }
}
