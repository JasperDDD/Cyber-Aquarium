#pragma once
/*
 * AQB1 Pure-C11 Streaming QOA BGM Player (16 kHz Mono, 3.2 bits/sample)
 * =====================================================================
 * - Zero heap allocations, zero external dependencies, ~160 bytes RAM state.
 * - Streams directly from Flash XIP (const uint8_t *) on ESP32-S3 Core 0.
 * - Fisher-Yates shuffle bag guarantees no back-to-back repeats across rounds.
 * - Smooth linear volume ramp + track fade-in/out eliminates speaker pops.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    BGM_SAMPLE_RATE = 16000,
    BGM_MAX_TRACKS  = 16,
    BGM_GAP_SAMPLES = 24000, /* 1.5 s gentle pause between songs */
    BGM_FADE_IN     = 4000,  /* 250 ms smooth fade-in */
    BGM_FADE_OUT    = 960,   /* 60 ms click-free fade-out on stop / skip */
    BGM_SCALE_MAX   = 8192,  /* matches TONE_MAX (-12 dBFS peak on MAX98357A) */
    BGM_SCALE_SHIFT = 15     /* (int32_t)sample * gain >> 15 */
};

typedef struct {
    uint32_t offset;
    uint32_t n_slices;
    uint32_t n_samples;
    uint32_t duration_ms;
} BgmTrackInfo;

typedef struct {
    const uint8_t *data;
    size_t size;
    unsigned tracks;
    BgmTrackInfo info[BGM_MAX_TRACKS];

    /* Shuffle bag state */
    uint32_t rng;
    uint8_t bag[BGM_MAX_TRACKS];
    uint8_t bag_pos;
    uint8_t current_track; /* 0..tracks-1, or 0xFF if uninitialized */

    /* Streaming QOA decoder state */
    int32_t history[4];
    int32_t weights[4];
    uint32_t slice_idx;
    uint32_t sample_pos;
    uint32_t gap_remaining;
    int16_t slice_pcm[20];
    uint8_t slice_pos;
    uint8_t slice_len;

    /* Smooth gain & fade envelopes (0..BGM_SCALE_MAX) */
    int32_t cur_gain;
    uint16_t skip_fade;  /* >0 when fading out to switch to next track */
    uint16_t stop_fade;  /* >0 when fading out to stop cleanly */
    bool stopping;
} BgmPlayer;

bool bgm_init(BgmPlayer *p, const uint8_t *data, size_t size);
void bgm_seed(BgmPlayer *p, uint32_t seed);
void bgm_start_random(BgmPlayer *p);
// Called only by the playback task after acquiring the I2S output.
void bgm_start_or_resume(BgmPlayer *p);
void bgm_request_next(BgmPlayer *p);
void bgm_request_stop(BgmPlayer *p);

/*
 * Decode `count` mono 16 kHz PCM samples into `out` scaled smoothly to
 * `target_peak` (0..BGM_SCALE_MAX, e.g. volume_peak(speaker_volume)).
 * `duck` halves amplitude briefly when mixing a foreground splash sound.
 * Returns true once a bgm_request_stop() fade-out has completed cleanly.
 */
bool bgm_render(BgmPlayer *p, int16_t *out, unsigned count, unsigned target_peak, bool duck);

/* 1-based current track index (1..tracks), or 0 if not started. */
static inline unsigned bgm_current_number(const BgmPlayer *p) {
    return (p && p->tracks && p->current_track < p->tracks) ? (unsigned)p->current_track + 1u : 0u;
}
