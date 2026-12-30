#include "reef_scan.h"

static unsigned lookup(const ReefPlayer *p, uint16_t c) {
    for (unsigned i = 0; i < 16; i++) if (c == p->color[i]) return i;
    if (c == 0xbfff) return p->color[0] == 0x2348 ? 6 : 8;
    if (c == 0xdca9) return 9;
    return 3;
}

static void apply_bold_palette(ReefScan *scan, const ReefPlayer *p, bool bold) {
    memcpy(scan->color, p->color, sizeof(scan->color));
    if (!bold) return;
#ifdef AQUARIUM_LOCAL_OTA
    unsigned theme = p->theme;
#else
    unsigned theme = 0;
#endif
    if (theme == 0) {
        scan->color[0] = p->color[0] == 0x2348 ? 0x254b : 0x3bd3;
        scan->color[1] = 0x3651;
        scan->color[4] = 0x453b;
    } else if (theme == 1) {
        scan->color[0] = 0x226e;
        scan->color[4] = 0x120d;
    } else if (theme == 2) {
        scan->color[0] = 0x4c4f;
        scan->color[4] = 0x232d;
    }
}

bool reef_pack(ReefScan *scan, const ReefPlayer *p, const uint16_t *frame, bool bold) {
    if (!p || !scan || !frame || !p->width || !p->height ||
        p->width > 480 || p->height > 480) return false;
    uint16_t above[480] = {0};
    unsigned n = 0, left = (480 - p->width) / 2, top = (480 - p->height) / 2;
    apply_bold_palette(scan, p, bold);
    for (unsigned y = 0; y < 480; y++) {
        scan->first[y] = (uint16_t)n;
        if (y < top || y >= top + p->height) continue;
        const uint16_t *src = frame + y * 480 + left;
        uint16_t prior = 0, run = 0;
        unsigned length = 0;
        for (unsigned x = 0; x < p->width; x++) {
            uint16_t c = src[x], original = c;
            if (!c && bold) c = prior ? prior : above[x];
            above[x] = prior = original;
            if (c && c == run && length < 8) {
                scan->spans[n - 1] += 512;
                length++;
            } else if (c) {
                if (n >= REEF_RUNS) return false;
                scan->spans[n++] = (uint16_t)((lookup(p, c) << 12) | (x + left));
                length = 1;
            }
            run = c;
        }
    }
    scan->first[480] = (uint16_t)n;
    return true;
}

#ifdef AQUARIUM_LOCAL_OTA
bool reef_pack_idx(ReefScan *scan, const ReefPlayer *p, const uint8_t *idx480, bool bold) {
    if (!p || !scan || !idx480 || !p->width || !p->height ||
        p->width > 480 || p->height > 480) return false;
    const unsigned w = p->width, h = p->height;
    const unsigned left = (480u - w) / 2u, top = (480u - h) / 2u;
    unsigned n = 0;
    apply_bold_palette(scan, p, bold);

    if (!bold) {
        for (unsigned y = 0; y < 480u; y++) {
            scan->first[y] = (uint16_t)n;
            if (y < top || y >= top + h) continue;
            const uint8_t *src = idx480 + y * 480u + left;
            uint8_t run = 0;
            unsigned length = 0;
            for (unsigned x = 0; x < w; ) {
                uint8_t c = src[x];
                if (!c) {
                    run = 0;
                    x++;
                    while (x + 4u <= w && !(src[x] | src[x + 1] | src[x + 2] | src[x + 3]))
                        x += 4u;
                    continue;
                }
                if (c == run && length < 8u) {
                    scan->spans[n - 1] += 512u;
                    length++;
                } else {
                    if (n >= REEF_RUNS) return false;
                    unsigned slot = (unsigned)((c - 1u) & 15u);
                    scan->spans[n++] = (uint16_t)((slot << 12) | (x + left));
                    length = 1u;
                    run = c;
                }
                x++;
            }
        }
        scan->first[480] = (uint16_t)n;
        return true;
    }

    uint8_t above[480] = {0};
    for (unsigned y = 0; y < 480u; y++) {
        scan->first[y] = (uint16_t)n;
        if (y < top || y >= top + h) continue;
        const uint8_t *src = idx480 + y * 480u + left;
        uint8_t prior = 0, run = 0;
        unsigned length = 0;
        for (unsigned x = 0; x < w; ) {
            if (!prior && !src[x] && !above[x]) {
                run = 0;
                x++;
                while (x + 4u <= w &&
                       !(src[x] | src[x + 1] | src[x + 2] | src[x + 3] |
                         above[x] | above[x + 1] | above[x + 2] | above[x + 3]))
                    x += 4u;
                continue;
            }
            uint8_t orig = src[x], c = orig;
            if (!c) c = prior ? prior : above[x];
            above[x] = prior = orig;
            if (c) {
                if (c == run && length < 8u) {
                    scan->spans[n - 1] += 512u;
                    length++;
                } else {
                    if (n >= REEF_RUNS) return false;
                    unsigned slot = (unsigned)((c - 1u) & 15u);
                    scan->spans[n++] = (uint16_t)((slot << 12) | (x + left));
                    length = 1u;
                    run = c;
                }
            } else {
                run = 0;
            }
            x++;
        }
    }
    scan->first[480] = (uint16_t)n;
    return true;
}
#endif
