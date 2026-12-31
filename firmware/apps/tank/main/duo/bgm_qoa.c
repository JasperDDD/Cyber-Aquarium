#include "bgm_qoa.h"
#include <string.h>

static const int16_t qoa_dequant_tab[16][8] = {
    {   1,    -1,    3,    -3,    5,    -5,     7,     -7},
    {   5,    -5,   18,   -18,   32,   -32,    49,    -49},
    {  16,   -16,   53,   -53,   95,   -95,   147,   -147},
    {  34,   -34,  113,  -113,  203,  -203,   315,   -315},
    {  63,   -63,  210,  -210,  378,  -378,   588,   -588},
    { 104,  -104,  345,  -345,  621,  -621,   966,   -966},
    { 158,  -158,  528,  -528,  950,  -950,  1477,  -1477},
    { 228,  -228,  760,  -760, 1368, -1368,  2128,  -2128},
    { 316,  -316, 1053, -1053, 1895, -1895,  2947,  -2947},
    { 422,  -422, 1405, -1405, 2529, -2529,  3934,  -3934},
    { 548,  -548, 1828, -1828, 3290, -3290,  5117,  -5117},
    { 696,  -696, 2320, -2320, 4176, -4176,  6496,  -6496},
    { 868,  -868, 2893, -2893, 5207, -5207,  8099,  -8099},
    {1064, -1064, 3548, -3548, 6386, -6386,  9933,  -9933},
    {1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005},
    {1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336},
};

static inline uint16_t rd16(const uint8_t *b) {
    return (uint16_t)((unsigned)b[0] | ((unsigned)b[1] << 8));
}

static inline uint32_t rd32(const uint8_t *b) {
    return (uint32_t)rd16(b) | ((uint32_t)rd16(b + 2) << 16);
}

static inline uint64_t rd64(const uint8_t *b) {
    return (uint64_t)rd32(b) | ((uint64_t)rd32(b + 4) << 32);
}

static uint32_t next_rng(BgmPlayer *p) {
    uint32_t x = p->rng ? p->rng : 0x6d2b79f5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    p->rng = x;
    return x;
}

static void refill_bag(BgmPlayer *p, uint8_t avoid_first) {
    for (unsigned i = 0; i < p->tracks; i++) p->bag[i] = (uint8_t)i;
    for (unsigned i = p->tracks; i > 1; i--) {
        unsigned j = next_rng(p) % i;
        uint8_t tmp = p->bag[i - 1];
        p->bag[i - 1] = p->bag[j];
        p->bag[j] = tmp;
    }
    if (p->tracks > 1 && avoid_first < p->tracks && p->bag[0] == avoid_first) {
        unsigned swap_idx = 1u + (next_rng(p) % (p->tracks - 1u));
        uint8_t tmp = p->bag[0];
        p->bag[0] = p->bag[swap_idx];
        p->bag[swap_idx] = tmp;
    }
    p->bag_pos = 0;
}

static void load_track(BgmPlayer *p, uint8_t idx) {
    p->current_track = idx;
    p->history[0] = p->history[1] = p->history[2] = p->history[3] = 0;
    p->weights[0] = 0;
    p->weights[1] = 0;
    p->weights[2] = -8192;
    p->weights[3] = 16384;
    p->slice_idx = 0;
    p->sample_pos = 0;
    p->slice_pos = 0;
    p->slice_len = 0;
    p->gap_remaining = 0;
    p->skip_fade = 0;
}

static void pick_next_track(BgmPlayer *p) {
    if (!p->tracks) return;
    if (p->bag_pos >= p->tracks) refill_bag(p, p->current_track);
    load_track(p, p->bag[p->bag_pos++]);
}

bool bgm_init(BgmPlayer *p, const uint8_t *data, size_t size) {
    if (!p || !data || size < 16) return false;
    memset(p, 0, sizeof(*p));
    if (memcmp(data, "AQB1", 4) != 0) return false;
    unsigned sr = rd16(data + 4);
    unsigned tracks = rd16(data + 6);
    uint32_t total = rd32(data + 8);
    uint32_t flags = rd32(data + 12);
    if (sr != BGM_SAMPLE_RATE || !tracks || tracks > BGM_MAX_TRACKS ||
        total != size || flags != 0)
        return false;
    size_t dir_end = 16u + (size_t)tracks * 16u;
    if (dir_end > size) return false;
    for (unsigned i = 0; i < tracks; i++) {
        const uint8_t *e = data + 16u + (size_t)i * 16u;
        BgmTrackInfo t = {
            .offset = rd32(e + 0),
            .n_slices = rd32(e + 4),
            .n_samples = rd32(e + 8),
            .duration_ms = rd32(e + 12),
        };
        if (t.offset < dir_end || t.offset > size || !t.n_slices || !t.n_samples) return false;
        if (t.n_slices > (size - t.offset) / 8u) return false;
        if ((t.n_samples - 1u) / 20u >= t.n_slices) return false;
        p->info[i] = t;
    }
    p->data = data;
    p->size = size;
    p->tracks = tracks;
    p->current_track = 0xFF;
    p->bag_pos = (uint8_t)tracks;
    p->rng = 0x9e3779b9u;
    return true;
}

void bgm_seed(BgmPlayer *p, uint32_t seed) {
    if (!p) return;
    p->rng = seed ? seed : 0x6d2b79f5u;
}

void bgm_start_random(BgmPlayer *p) {
    if (!p || !p->tracks) return;
    p->stopping = false;
    p->stop_fade = 0;
    p->skip_fade = 0;
    p->cur_gain = 0;
    p->bag_pos = (uint8_t)p->tracks;
    pick_next_track(p);
}

void bgm_start_or_resume(BgmPlayer *p) {
    if (!p || !p->tracks) return;
    if (p->current_track >= p->tracks) {
        bgm_start_random(p);
        return;
    }
    // Preserve the decoder history, partially consumed slice and shuffle bag.
    // Restart the gain ramp from silence after the previous 60 ms fade-out.
    p->stopping = false;
    p->stop_fade = p->skip_fade = 0;
    p->cur_gain = 0;
    if (p->gap_remaining || p->sample_pos >= p->info[p->current_track].n_samples)
        pick_next_track(p);
}

void bgm_request_next(BgmPlayer *p) {
    if (!p || !p->tracks || p->stopping) return;
    if (p->gap_remaining > 0 || p->current_track >= p->tracks) {
        pick_next_track(p);
    } else if (!p->skip_fade) {
        p->skip_fade = BGM_FADE_OUT;
    }
}

void bgm_request_stop(BgmPlayer *p) {
    if (!p) return;
    if (!p->stopping) {
        p->stopping = true;
        p->stop_fade = BGM_FADE_OUT;
    }
}

static void decode_slice(BgmPlayer *p) {
    const BgmTrackInfo *t = &p->info[p->current_track];
    uint64_t slice = rd64(p->data + t->offset + (size_t)p->slice_idx * 8u);
    p->slice_idx++;
    unsigned sf = (unsigned)(slice & 15u);
    uint32_t rem = t->n_samples - p->sample_pos;
    unsigned len = rem < 20u ? (unsigned)rem : 20u;
    for (unsigned i = 0; i < len; i++) {
        int32_t predicted = (p->weights[0] * p->history[0] +
                             p->weights[1] * p->history[1] +
                             p->weights[2] * p->history[2] +
                             p->weights[3] * p->history[3]) >> 13;
        unsigned qr = (unsigned)((slice >> (4u + i * 3u)) & 7u);
        int32_t dq = qoa_dequant_tab[sf][qr];
        int32_t s = predicted + dq;
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        int32_t delta = dq >> 4;
        for (int k = 0; k < 4; k++) {
            p->weights[k] += p->history[k] < 0 ? -delta : delta;
        }
        p->history[0] = p->history[1];
        p->history[1] = p->history[2];
        p->history[2] = p->history[3];
        p->history[3] = s;
        p->slice_pcm[i] = (int16_t)s;
    }
    p->slice_pos = 0;
    p->slice_len = (uint8_t)len;
}

bool bgm_render(BgmPlayer *p, int16_t *out, unsigned count, unsigned target_peak, bool duck) {
    if (!p || !out || !p->tracks) {
        if (out && count) memset(out, 0, count * sizeof(*out));
        return true;
    }
    if (p->current_track >= p->tracks) pick_next_track(p);
    if (target_peak > BGM_SCALE_MAX) target_peak = BGM_SCALE_MAX;
    int32_t goal = duck ? (int32_t)(target_peak / 2u) : (int32_t)target_peak;

    for (unsigned i = 0; i < count; i++) {
        if (p->stopping && p->stop_fade == 0) {
            out[i] = 0;
            continue;
        }
        /* Smooth per-sample gain slewing (~4 ms across full range) eliminates zipper noise */
        if (p->cur_gain < goal) {
            int32_t step = goal - p->cur_gain;
            p->cur_gain += step > 16 ? 16 : step;
        } else if (p->cur_gain > goal) {
            int32_t step = p->cur_gain - goal;
            p->cur_gain -= step > 16 ? 16 : step;
        }

        int32_t raw = 0;
        if (p->gap_remaining > 0) {
            p->gap_remaining--;
            if (p->gap_remaining == 0 && !p->stopping) pick_next_track(p);
        } else {
            const BgmTrackInfo *t = &p->info[p->current_track];
            if (p->sample_pos >= t->n_samples) {
                p->gap_remaining = BGM_GAP_SAMPLES;
            } else {
                if (p->slice_pos >= p->slice_len) decode_slice(p);
                raw = p->slice_pcm[p->slice_pos++];
                /* Gentle 250 ms track fade-in */
                if (p->sample_pos < BGM_FADE_IN) {
                    raw = (raw * (int32_t)p->sample_pos) / BGM_FADE_IN;
                }
                p->sample_pos++;
                if (p->sample_pos >= t->n_samples && !p->stopping) {
                    p->gap_remaining = BGM_GAP_SAMPLES;
                }
            }
        }

        if (p->skip_fade > 0) {
            raw = (raw * (int32_t)p->skip_fade) / BGM_FADE_OUT;
            p->skip_fade--;
            if (p->skip_fade == 0 && !p->stopping) pick_next_track(p);
        }
        if (p->stopping && p->stop_fade > 0) {
            raw = (raw * (int32_t)p->stop_fade) / BGM_FADE_OUT;
            p->stop_fade--;
        }

        int32_t scaled = (raw * p->cur_gain) >> BGM_SCALE_SHIFT;
        if (scaled > 12288) scaled = 12288;
        else if (scaled < -12288) scaled = -12288;
        out[i] = (int16_t)scaled;
    }
    return p->stopping && p->stop_fade == 0;
}
