#pragma once
/*
 * AQD5 / AQD6 Pure-C99 Freestanding LZ4-Compressed Asset Decoder & Cache
 * ======================================================================
 * Zero external dependencies: compiles cleanly with BOTH:
 *   - gcc -O3 -Wall -Wextra -Werror (host / ESP32-S3 / OpenMP)
 *   - clang --target=wasm32 -O3 -ffreestanding -fno-builtin -Wall -Wextra -Werror
 *
 * Formats supported:
 *   - AQD5: 300x308 baked 6-layer LZ4 (unified world + clustered sprites + SoA cmds)
 *   - AQD6: Native multi-resolution (50/60/70/full 480x480) tight-bbox deduplicated
 *           sprites + native static scenery + precomputed bubble table + real-time C
 *           vector dynamic ecology (reef_world.h) + identical SoA track commands!
 *
 * Thread safety & RAM placement:
 *   - Under OpenMP (_OPENMP defined), cache is _Thread_local (zero locks).
 *   - On ESP32-S3 (ESP_PLATFORM), cache lives in EXT_RAM_BSS_ATTR (8 MiB PSRAM,
 *     0 bytes internal DRAM; accessed only by Core 1 render task, never in ISR).
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "reef_world.h"
#if defined(ESP_PLATFORM)
#include "esp_attr.h"
#endif

enum {
    AQD_MAX_BYTES      = 0xBED000u,  // Net space in the shared 16 MiB layout
    AQD5_HEADER_SIZE   = 64,
    AQD5_TRACK_DIR     = 16,
    AQD5_WORLD_ENTRY   = 8,
    AQD5_SPR_MAP_ENTRY = 4,
    AQD5_SPR_ENTRY     = 8,
    AQD5_CMD_ENTRY     = 12,
    AQD6_BANK_ENTRY    = 32,

    AQD5_WORLD_K_MAX   = 24,
    AQD5_SPR_SLOT_MAX  = 64,
    AQD6_MAX_BANKS     = 4,
    AQD6_BUB_K_MAX     = 240,
    AQD6_MAX_FRAME_BUB = 48,

    /* Lives in PSRAM on ESP32-S3 (EXT_RAM_BSS_ATTR): 0 bytes internal DRAM! */
    AQD5_WORLD_CAP     = 38912, /* 38 KiB: AQD5 world chunks & cmd LZ4 staging */
    AQD5_SPR_CAP       = 65536, /* 64 KiB per way (2 ways = 128 KiB: hero + guest) */
    AQD6_STATIC_CAP    = 24576, /* 24 KiB: decompressed native static_bg + static_fg */
    AQD6_BUB_CAP       = 12288, /* 12 KiB: decompressed 120-frame bubble chunk */
    AQD5_CMD_MAIN_MAX  = 2048,  /* 2048 owned cmds + 1 prev overlap = 16,392 B */
    AQD5_CMD_SMALL_MAX = 256,   /* 256 owned cmds + 1 prev overlap = 2,056 B */

    AQD5_FLAG_SOA_CMD  = 1u
};

/* Per-resolution native bank descriptor for AQD6 */
typedef struct {
    uint16_t lens;
    uint16_t width, height;
    uint16_t guest_flip_shift;
    uint16_t n_spr_chunks;
    uint16_t static_bg_rlen, static_fg_rlen, static_clen;
    uint32_t off_static;
    uint32_t off_spr_map;
    uint32_t off_spr_dir;
} Aqd6Bank;

/* Compact parsed index offsets (lives inside ReefPlayer) */
typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t width, height, fps;
    uint16_t tracks, frames, backgrounds;
    uint16_t world_k, n_world_chunks, n_spr_chunks, n_cmd_chunks;
    uint16_t flags, n_sprites;
    uint32_t off_world_dir;
    uint32_t off_spr_map;
    uint32_t off_spr_dir;
    uint32_t off_cmd_dir;
    uint32_t off_static;
    uint16_t static_bg_len, static_fg_len;
    uint16_t palette[16];
    /* AQD6 native multi-resolution fields */
    bool     is_aqd6;
    uint8_t  n_banks;
    uint16_t n_unique_spr;
    uint16_t bub_k, n_bub_chunks;
    uint32_t bg_seed;
    uint32_t off_spr_lmap;
    uint32_t off_bub_dir;
    Aqd6Bank banks[AQD6_MAX_BANKS];
} Aqd5Index;

/* Command lookup result with O(1) prev & next_at (by-value: immune to cache eviction!) */
typedef struct {
    uint8_t  cmd[8];   /* 8-byte little-endian <HHHBB: at, hero, guest, x, gx */
    uint8_t  prev[8];  /* previous command bytes (valid iff has_prev == true) */
    uint16_t next_at;  /* timestamp of next command, or track duration if last */
    bool     has_prev; /* false iff command index == 0 in track */
} Aqd5CmdView;

/* Decompression cache (in PSRAM on ESP32-S3, _Thread_local under OpenMP) */
typedef struct {
    const uint8_t *world_src;
    uint32_t world_chunk;
    uint16_t world_items;
    uint16_t world_off[AQD5_WORLD_K_MAX * 2 + 1];
    uint8_t  world_buf[AQD5_WORLD_CAP];

    const uint8_t *spr_src[2];
    uint8_t  spr_bank[2];
    uint32_t spr_chunk[2];
    uint16_t spr_items[2];
    uint16_t spr_off[2][AQD5_SPR_SLOT_MAX + 1];
    uint8_t  spr_lru;
    uint8_t  spr_buf[2][AQD5_SPR_CAP];

    const uint8_t *static_src;
    uint8_t  static_bank;
    uint16_t static_bg_len, static_fg_len;
    uint8_t  static_buf[AQD6_STATIC_CAP];

    const uint8_t *bub_src;
    uint32_t bub_chunk;
    uint16_t bub_m;
    uint16_t bub_rlen;
    uint8_t  bub_buf[AQD6_BUB_CAP];

    const uint8_t *cmd_main_src;
    uint32_t cmd_main_chunk;
    uint16_t cmd_main_m;
    uint8_t  cmd_main_has_prev;
    uint8_t  cmd_main_buf[(AQD5_CMD_MAIN_MAX + 1) * 8];

    const uint8_t *cmd_small_src;
    uint32_t cmd_small_chunk;
    uint16_t cmd_small_m;
    uint8_t  cmd_small_has_prev;
    uint8_t  cmd_small_buf[(AQD5_CMD_SMALL_MAX + 1) * 8];

    uint64_t stat_world_hits, stat_world_misses;
    uint64_t stat_spr_hits, stat_spr_misses;
    uint64_t stat_cmd_hits, stat_cmd_misses;
} Aqd5Cache;

#ifdef AQD5_IMPLEMENTATION

#if defined(_OPENMP)
static _Thread_local Aqd5Cache g_aqd5_cache;
#elif defined(ESP_PLATFORM)
static EXT_RAM_BSS_ATTR Aqd5Cache g_aqd5_cache;
#else
static Aqd5Cache g_aqd5_cache;
#endif

static inline unsigned aqd5_u16(const uint8_t *b) {
    return (unsigned)b[0] | ((unsigned)b[1] << 8);
}

static inline uint32_t aqd5_u32(const uint8_t *b) {
    return (uint32_t)aqd5_u16(b) | ((uint32_t)aqd5_u16(b + 2) << 16);
}

static void aqd5_cache_reset(void) {
    g_aqd5_cache.world_src = NULL;
    g_aqd5_cache.spr_src[0] = NULL;
    g_aqd5_cache.spr_src[1] = NULL;
    g_aqd5_cache.static_src = NULL;
    g_aqd5_cache.bub_src = NULL;
    g_aqd5_cache.cmd_main_src = NULL;
    g_aqd5_cache.cmd_small_src = NULL;
    g_aqd5_cache.spr_lru = 0;
    g_aqd5_cache.stat_world_hits = 0;
    g_aqd5_cache.stat_world_misses = 0;
    g_aqd5_cache.stat_spr_hits = 0;
    g_aqd5_cache.stat_spr_misses = 0;
    g_aqd5_cache.stat_cmd_hits = 0;
    g_aqd5_cache.stat_cmd_misses = 0;
}

/* Standard LZ4 Raw Block Decoder with full bounds checks. */
static int aqd5_lz4_decode(const uint8_t *src, size_t src_len,
                           uint8_t *dst, size_t dst_cap) {
    const uint8_t *ip = src, *iend = src + src_len;
    uint8_t *op = dst, *oend = dst + dst_cap;
    while (ip < iend) {
        unsigned tok = *ip++;
        size_t lit = tok >> 4;
        if (lit == 15u) {
            unsigned s;
            do {
                if (ip >= iend) return -1;
                s = *ip++;
                lit += s;
            } while (s == 255u);
        }
        if (lit > (size_t)(iend - ip) || lit > (size_t)(oend - op)) return -1;
        if (lit) {
            memcpy(op, ip, lit);
            ip += lit;
            op += lit;
        }
        if (ip == iend) break;
        if ((size_t)(iend - ip) < 2u) return -1;
        unsigned off = (unsigned)ip[0] | ((unsigned)ip[1] << 8);
        ip += 2;
        if (!off || off > (size_t)(op - dst)) return -1;
        size_t mlen = (tok & 15u) + 4u;
        if ((tok & 15u) == 15u) {
            unsigned s;
            do {
                if (ip >= iend) return -1;
                s = *ip++;
                mlen += s;
            } while (s == 255u);
        }
        if (mlen > (size_t)(oend - op)) return -1;
        const uint8_t *ref = op - off;
        while (mlen--) *op++ = *ref++;
    }
    return (int)(op - dst);
}

static void aqd5_untranspose_cmds(const uint8_t *src, uint8_t *dst, unsigned m) {
    const uint8_t *p_dthi = src + 0u * m;
    const uint8_t *p_dghi = src + 1u * m;
    const uint8_t *p_dhhi = src + 2u * m;
    const uint8_t *p_dgx  = src + 3u * m;
    const uint8_t *p_dx   = src + 4u * m;
    const uint8_t *p_dtlo = src + 5u * m;
    const uint8_t *p_dhlo = src + 6u * m;
    const uint8_t *p_dglo = src + 7u * m;
    uint16_t at = 0, h = 0, g = 0;
    uint8_t x = 0, gx = 0;
    for (unsigned i = 0; i < m; i++) {
        uint16_t dt = (uint16_t)p_dtlo[i] | ((uint16_t)p_dthi[i] << 8);
        uint16_t dh = (uint16_t)p_dhlo[i] | ((uint16_t)p_dhhi[i] << 8);
        uint16_t dg = (uint16_t)p_dglo[i] | ((uint16_t)p_dghi[i] << 8);
        at = (uint16_t)(at + dt);
        h ^= dh;
        g ^= dg;
        x = (uint8_t)(x + p_dx[i]);
        gx = (uint8_t)(gx + p_dgx[i]);
        uint8_t *o = dst + i * 8u;
        o[0] = (uint8_t)(at & 0xFFu); o[1] = (uint8_t)(at >> 8);
        o[2] = (uint8_t)(h  & 0xFFu); o[3] = (uint8_t)(h  >> 8);
        o[4] = (uint8_t)(g  & 0xFFu); o[5] = (uint8_t)(g  >> 8);
        o[6] = x;
        o[7] = gx;
    }
}

static inline const uint8_t *aqd5_track_entry(const Aqd5Index *idx, unsigned track) {
    return idx->data + AQD5_HEADER_SIZE + (size_t)track * AQD5_TRACK_DIR;
}

static bool aqd5_validate_cmds(const uint8_t *data, size_t size, unsigned nt,
                               size_t off_cdir, unsigned n_cc) {
    unsigned expected_cc = 0;
    for (unsigned k = 0; k < nt; k++) {
        const uint8_t *te = data + AQD5_HEADER_SIZE + (size_t)k * AQD5_TRACK_DIR;
        unsigned fc = aqd5_u16(te), cc = aqd5_u16(te + 2);
        uint32_t dur = aqd5_u32(te + 4), cnt = aqd5_u32(te + 8);
        if (fc != expected_cc || !cc || fc + cc > n_cc || !dur || dur > 65535u || !cnt || cnt > dur)
            return false;
        expected_cc += cc;
        uint32_t sum_cmds = 0;
        unsigned prev_at = 0;
        for (unsigned j = 0; j < cc; j++) {
            const uint8_t *ce = data + off_cdir + (size_t)(fc + j) * AQD5_CMD_ENTRY;
            uint32_t coff = aqd5_u32(ce);
            unsigned clen = aqd5_u16(ce + 4), first_at = aqd5_u16(ce + 6);
            unsigned n_cmds = aqd5_u16(ce + 8), cflags = aqd5_u16(ce + 10);
            unsigned has_prev = (j > 0u) ? 1u : 0u;
            if (!clen || !n_cmds || n_cmds > AQD5_CMD_MAIN_MAX || cflags != has_prev) return false;
            if (j == 0u ? (first_at != 0u) : (first_at <= prev_at)) return false;
            if (first_at >= dur || (size_t)coff + clen > size) return false;
            prev_at = first_at;
            sum_cmds += n_cmds;
        }
        if (sum_cmds != cnt) return false;
    }
    return expected_cc == n_cc;
}

/* Validate & parse AQD6 native multi-resolution binary */
static bool aqd6_parse(Aqd5Index *idx, const uint8_t *data, size_t size) {
    if (!idx || !data || size < AQD5_HEADER_SIZE || size > AQD_MAX_BYTES) return false;
    if (memcmp(data, "AQD6", 4) != 0) return false;
    unsigned w = aqd5_u16(data + 4), h = aqd5_u16(data + 6), fps = aqd5_u16(data + 8);
    unsigned nt = aqd5_u16(data + 10), nf = aqd5_u16(data + 12), nb = aqd5_u16(data + 14);
    unsigned n_banks = aqd5_u16(data + 48), n_uspr = aqd5_u16(data + 50);
    unsigned n_cc = aqd5_u16(data + 52), bub_k = aqd5_u16(data + 54);
    uint32_t bg_seed = aqd5_u32(data + 56), payload_end = aqd5_u32(data + 60);

    if (w != 300u || h != 308u || fps != 24u || payload_end != size) return false;
    if (nt < 2u || nt > 64u || !nb || !n_banks || n_banks > AQD6_MAX_BANKS) return false;
    if (!n_uspr || !n_cc || !bub_k || bub_k > AQD6_BUB_K_MAX) return false;
    unsigned spr_base = 2u + 2u * nb;
    if (spr_base >= nf) return false;
    unsigned n_sprites = nf - spr_base;
    if (n_sprites > 0x07ffu) return false;

    unsigned n_bc = (nb + bub_k - 1u) / bub_k;
    size_t off_cdir = AQD5_HEADER_SIZE + (size_t)nt * AQD5_TRACK_DIR;
    size_t off_lmap = off_cdir + (size_t)n_cc * AQD5_CMD_ENTRY;
    size_t off_bdir = off_lmap + (size_t)n_sprites * 4u;
    size_t off_bkdir = off_bdir + (size_t)n_bc * AQD5_WORLD_ENTRY;
    size_t dir_end = off_bkdir + (size_t)n_banks * AQD6_BANK_ENTRY;
    if (dir_end > size) return false;

    if (!aqd5_validate_cmds(data, size, nt, off_cdir, n_cc)) return false;

    for (unsigned s = 0; s < n_sprites; s++) {
        const uint8_t *le = data + off_lmap + (size_t)s * 4u;
        if (aqd5_u16(le) >= n_uspr) return false;
    }

    for (unsigned bc = 0; bc < n_bc; bc++) {
        const uint8_t *e = data + off_bdir + (size_t)bc * AQD5_WORLD_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        unsigned rem = nb - bc * bub_k;
        unsigned m = rem < bub_k ? rem : bub_k;
        if (!clen || rlen < (m + 1u) * 2u || rlen > AQD6_BUB_CAP || (size_t)coff + clen > size)
            return false;
    }

    Aqd6Bank banks[AQD6_MAX_BANKS];
    memset(banks, 0, sizeof(banks));
    for (unsigned b = 0; b < n_banks; b++) {
        const uint8_t *be = data + off_bkdir + (size_t)b * AQD6_BANK_ENTRY;
        banks[b].lens             = (uint16_t)aqd5_u16(be + 0);
        banks[b].width            = (uint16_t)aqd5_u16(be + 2);
        banks[b].height           = (uint16_t)aqd5_u16(be + 4);
        banks[b].guest_flip_shift = (uint16_t)aqd5_u16(be + 6);
        banks[b].n_spr_chunks     = (uint16_t)aqd5_u16(be + 8);
        banks[b].static_bg_rlen   = (uint16_t)aqd5_u16(be + 10);
        banks[b].static_fg_rlen   = (uint16_t)aqd5_u16(be + 12);
        banks[b].static_clen      = (uint16_t)aqd5_u16(be + 14);
        banks[b].off_static       = aqd5_u32(be + 16);
        banks[b].off_spr_map      = aqd5_u32(be + 20);
        banks[b].off_spr_dir      = aqd5_u32(be + 24);
        if (!banks[b].width || banks[b].width > 480u || !banks[b].height || banks[b].height > 480u)
            return false;
        if (!banks[b].n_spr_chunks || !banks[b].static_bg_rlen || !banks[b].static_fg_rlen || !banks[b].static_clen)
            return false;
        if ((size_t)banks[b].static_bg_rlen + banks[b].static_fg_rlen > AQD6_STATIC_CAP) return false;
        if ((size_t)banks[b].off_static + banks[b].static_clen > size) return false;
        if ((size_t)banks[b].off_spr_map + (size_t)n_uspr * AQD5_SPR_MAP_ENTRY > size) return false;
        if ((size_t)banks[b].off_spr_dir + (size_t)banks[b].n_spr_chunks * AQD5_SPR_ENTRY > size) return false;
        for (unsigned u = 0; u < n_uspr; u++) {
            const uint8_t *me = data + banks[b].off_spr_map + (size_t)u * AQD5_SPR_MAP_ENTRY;
            if (aqd5_u16(me) >= banks[b].n_spr_chunks || aqd5_u16(me + 2) >= AQD5_SPR_SLOT_MAX)
                return false;
        }
        for (unsigned sc = 0; sc < banks[b].n_spr_chunks; sc++) {
            const uint8_t *se = data + banks[b].off_spr_dir + (size_t)sc * AQD5_SPR_ENTRY;
            uint32_t coff = aqd5_u32(se);
            unsigned clen = aqd5_u16(se + 4), rlen = aqd5_u16(se + 6);
            if (!clen || rlen < 4u || rlen > AQD5_SPR_CAP || (size_t)coff + clen > size)
                return false;
        }
    }

    *idx = (Aqd5Index){
        .data = data, .size = size,
        .width = (uint16_t)w, .height = (uint16_t)h, .fps = (uint16_t)fps,
        .tracks = (uint16_t)nt, .frames = (uint16_t)nf, .backgrounds = (uint16_t)nb,
        .n_cmd_chunks = (uint16_t)n_cc, .flags = AQD5_FLAG_SOA_CMD, .n_sprites = (uint16_t)n_sprites,
        .off_cmd_dir = (uint32_t)off_cdir,
        .is_aqd6 = true, .n_banks = (uint8_t)n_banks, .n_unique_spr = (uint16_t)n_uspr,
        .bub_k = (uint16_t)bub_k, .n_bub_chunks = (uint16_t)n_bc,
        .bg_seed = bg_seed,
        .off_spr_lmap = (uint32_t)off_lmap, .off_bub_dir = (uint32_t)off_bdir,
    };
    memcpy(idx->banks, banks, sizeof(banks));
    for (unsigned i = 0; i < 16u; i++) idx->palette[i] = (uint16_t)aqd5_u16(data + 16u + 2u * i);
    return true;
}

/* Validate & parse AQD5 (or dispatch to AQD6) */
static bool aqd5_parse(Aqd5Index *idx, const uint8_t *data, size_t size) {
    if (!idx || !data || size < AQD5_HEADER_SIZE || size > AQD_MAX_BYTES) return false;
    if (memcmp(data, "AQD6", 4) == 0) return aqd6_parse(idx, data, size);
    if (memcmp(data, "AQD5", 4) != 0) return false;
    unsigned w = aqd5_u16(data + 4), h = aqd5_u16(data + 6), fps = aqd5_u16(data + 8);
    unsigned nt = aqd5_u16(data + 10), nf = aqd5_u16(data + 12), nb = aqd5_u16(data + 14);
    unsigned wk = aqd5_u16(data + 48), n_sc = aqd5_u16(data + 50);
    unsigned n_cc = aqd5_u16(data + 52), flags = aqd5_u16(data + 54);
    uint32_t off_static = aqd5_u32(data + 56), payload_end = aqd5_u32(data + 60);

    if (w != 300u || h != 308u || fps != 24u || payload_end != size) return false;
    if (nt < 2u || nt > 64u || !nb || !wk || wk > AQD5_WORLD_K_MAX) return false;
    if (flags != AQD5_FLAG_SOA_CMD) return false;
    unsigned spr_base = 2u + 2u * nb;
    if (spr_base >= nf) return false;
    unsigned n_sprites = nf - spr_base;
    if (n_sprites > 0x07ffu || !n_sc || !n_cc) return false;

    unsigned n_wc = (nb + wk - 1u) / wk;
    size_t off_wdir = AQD5_HEADER_SIZE + (size_t)nt * AQD5_TRACK_DIR;
    size_t off_smap = off_wdir + (size_t)n_wc * AQD5_WORLD_ENTRY;
    size_t off_sdir = off_smap + (size_t)n_sprites * AQD5_SPR_MAP_ENTRY;
    size_t off_cdir = off_sdir + (size_t)n_sc * AQD5_SPR_ENTRY;
    size_t dir_end  = off_cdir + (size_t)n_cc * AQD5_CMD_ENTRY;
    if (dir_end > size || off_static < dir_end || off_static + 4u > size) return false;

    unsigned sbg_len = aqd5_u16(data + off_static);
    unsigned sfg_len = aqd5_u16(data + off_static + 2u);
    if (!sbg_len || !sfg_len || (size_t)off_static + 4u + sbg_len + sfg_len > size) return false;

    for (unsigned wc = 0; wc < n_wc; wc++) {
        const uint8_t *e = data + off_wdir + (size_t)wc * AQD5_WORLD_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        unsigned rem = nb - wc * wk;
        unsigned m = rem < wk ? rem : wk;
        if (!clen || rlen < 4u * m || rlen > AQD5_WORLD_CAP || (size_t)coff + clen > size)
            return false;
    }

    for (unsigned s = 0; s < n_sprites; s++) {
        const uint8_t *e = data + off_smap + (size_t)s * AQD5_SPR_MAP_ENTRY;
        unsigned cid = aqd5_u16(e), slot = aqd5_u16(e + 2);
        if (cid >= n_sc || slot >= AQD5_SPR_SLOT_MAX) return false;
    }
    for (unsigned sc = 0; sc < n_sc; sc++) {
        const uint8_t *e = data + off_sdir + (size_t)sc * AQD5_SPR_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        if (!clen || rlen < 4u || rlen > AQD5_SPR_CAP || (size_t)coff + clen > size)
            return false;
    }

    if (!aqd5_validate_cmds(data, size, nt, off_cdir, n_cc)) return false;

    *idx = (Aqd5Index){
        .data = data, .size = size,
        .width = (uint16_t)w, .height = (uint16_t)h, .fps = (uint16_t)fps,
        .tracks = (uint16_t)nt, .frames = (uint16_t)nf, .backgrounds = (uint16_t)nb,
        .world_k = (uint16_t)wk, .n_world_chunks = (uint16_t)n_wc,
        .n_spr_chunks = (uint16_t)n_sc, .n_cmd_chunks = (uint16_t)n_cc,
        .flags = (uint16_t)flags, .n_sprites = (uint16_t)n_sprites,
        .off_world_dir = (uint32_t)off_wdir,
        .off_spr_map = (uint32_t)off_smap,
        .off_spr_dir = (uint32_t)off_sdir,
        .off_cmd_dir = (uint32_t)off_cdir,
        .off_static = off_static,
        .static_bg_len = (uint16_t)sbg_len,
        .static_fg_len = (uint16_t)sfg_len,
    };
    for (unsigned i = 0; i < 16u; i++) idx->palette[i] = (uint16_t)aqd5_u16(data + 16u + 2u * i);
    return true;
}

/* ---- AQD6 Bank, Static Scenery, Bubble Table & Tight-BBox Sprite Accessors ---- */

static int aqd6_find_bank(const Aqd5Index *idx, unsigned lens) {
    if (!idx || !idx->is_aqd6) return -1;
    for (unsigned b = 0; b < idx->n_banks; b++) {
        if (idx->banks[b].lens == lens) return (int)b;
    }
    return -1;
}

static bool aqd6_get_static(const Aqd5Index *idx, unsigned bank, bool is_fg,
                            const uint8_t **out_ptr, size_t *out_len) {
    if (!idx || !idx->is_aqd6 || bank >= idx->n_banks || !out_ptr || !out_len) return false;
    Aqd5Cache *c = &g_aqd5_cache;
    const Aqd6Bank *bk = &idx->banks[bank];
    if (c->static_src != idx->data || c->static_bank != bank) {
        c->static_src = NULL;
        size_t rlen = (size_t)bk->static_bg_rlen + (size_t)bk->static_fg_rlen;
        if (rlen > AQD6_STATIC_CAP) return false;
        int dn = aqd5_lz4_decode(idx->data + bk->off_static, bk->static_clen, c->static_buf, rlen);
        if (dn != (int)rlen) return false;
        c->static_bg_len = bk->static_bg_rlen;
        c->static_fg_len = bk->static_fg_rlen;
        c->static_bank = (uint8_t)bank;
        c->static_src = idx->data;
    }
    if (!is_fg) {
        *out_ptr = c->static_buf;
        *out_len = c->static_bg_len;
    } else {
        *out_ptr = c->static_buf + c->static_bg_len;
        *out_len = c->static_fg_len;
    }
    return true;
}

static bool aqd6_get_bubbles(const Aqd5Index *idx, unsigned back,
                             Aqd6Bubble *out_bubs, unsigned max_bubs, unsigned *out_count) {
    if (!idx || !idx->is_aqd6 || back >= idx->backgrounds || !out_bubs || !out_count) return false;
    const unsigned bk = idx->bub_k;
    const unsigned bc = back / bk;
    const unsigned rem = idx->backgrounds - bc * bk;
    const unsigned m = rem < bk ? rem : bk;
    const unsigned local = back % bk;
    Aqd5Cache *c = &g_aqd5_cache;
    if (c->bub_src != idx->data || c->bub_chunk != bc) {
        c->bub_src = NULL;
        const uint8_t *e = idx->data + idx->off_bub_dir + (size_t)bc * AQD5_WORLD_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        if (rlen > AQD6_BUB_CAP) return false;
        int dn = aqd5_lz4_decode(idx->data + coff, clen, c->bub_buf, rlen);
        if (dn != (int)rlen) return false;
        c->bub_m = (uint16_t)m;
        c->bub_rlen = (uint16_t)rlen;
        c->bub_chunk = bc;
        c->bub_src = idx->data;
    }
    if (local >= c->bub_m) return false;
    const unsigned i0 = aqd5_u16(c->bub_buf + local * 2u);
    const unsigned i1 = aqd5_u16(c->bub_buf + (local + 1u) * 2u);
    if (i1 < i0) return false;
    const size_t base = (size_t)(c->bub_m + 1u) * 2u;
    if (base + (size_t)i1 * 8u > c->bub_rlen) return false;
    unsigned cnt = i1 - i0;
    if (cnt > max_bubs) cnt = max_bubs;
    for (unsigned j = 0; j < cnt; j++) {
        const uint8_t *p = c->bub_buf + base + (size_t)(i0 + j) * 8u;
        out_bubs[j].x_q4     = (int16_t)aqd5_u16(p + 0);
        out_bubs[j].y_q4     = (int16_t)aqd5_u16(p + 2);
        out_bubs[j].r_q4     = p[4];
        out_bubs[j].scale_q8 = p[5];
        out_bubs[j].source   = p[6];
        out_bubs[j].flags    = p[7];
    }
    *out_count = cnt;
    return true;
}

/* Fetch tight-bbox RLE sprite for logical sprite index s (0..n_sprites-1) in bank */
static bool aqd6_get_sprite(const Aqd5Index *idx, unsigned bank, unsigned s,
                            const uint8_t **out_ptr, size_t *out_len,
                            bool *out_mirror, bool *out_is_guest) {
    if (!idx || !idx->is_aqd6 || bank >= idx->n_banks || s >= idx->n_sprites || !out_ptr || !out_len)
        return false;
    const uint8_t *le = idx->data + idx->off_spr_lmap + (size_t)s * 4u;
    const unsigned uid = aqd5_u16(le);
    const uint8_t lflags = le[2];
    if (out_mirror) *out_mirror = (lflags & 1u) != 0u;
    if (out_is_guest) *out_is_guest = (lflags & 2u) != 0u;

    const Aqd6Bank *bk = &idx->banks[bank];
    const uint8_t *me = idx->data + bk->off_spr_map + (size_t)uid * AQD5_SPR_MAP_ENTRY;
    const unsigned sc = aqd5_u16(me), slot = aqd5_u16(me + 2);

    Aqd5Cache *c = &g_aqd5_cache;
    unsigned way;
    if (c->spr_src[0] == idx->data && c->spr_bank[0] == bank && c->spr_chunk[0] == sc) {
        way = 0u;
        c->spr_lru = 1u;
        c->stat_spr_hits++;
    } else if (c->spr_src[1] == idx->data && c->spr_bank[1] == bank && c->spr_chunk[1] == sc) {
        way = 1u;
        c->spr_lru = 0u;
        c->stat_spr_hits++;
    } else {
        c->stat_spr_misses++;
        way = c->spr_lru;
        c->spr_src[way] = NULL;
        const uint8_t *e = idx->data + bk->off_spr_dir + (size_t)sc * AQD5_SPR_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        int dn = aqd5_lz4_decode(idx->data + coff, clen, c->spr_buf[way], rlen);
        if (dn != (int)rlen) return false;
        unsigned cnt = aqd5_u16(c->spr_buf[way]);
        if (!cnt || cnt > AQD5_SPR_SLOT_MAX || 2u + cnt * 2u > rlen) return false;
        uint32_t pos = 2u + cnt * 2u;
        for (unsigned i = 0; i < cnt; i++) {
            c->spr_off[way][i] = (uint16_t)pos;
            pos += aqd5_u16(c->spr_buf[way] + 2u + i * 2u);
        }
        if (pos != rlen) return false;
        c->spr_off[way][cnt] = (uint16_t)pos;
        c->spr_items[way] = (uint16_t)cnt;
        c->spr_bank[way] = (uint8_t)bank;
        c->spr_chunk[way] = sc;
        c->spr_src[way] = idx->data;
        c->spr_lru = (uint8_t)(way ^ 1u);
    }
    if (slot >= c->spr_items[way]) return false;
    *out_ptr = c->spr_buf[way] + c->spr_off[way][slot];
    *out_len = (size_t)(c->spr_off[way][slot + 1u] - c->spr_off[way][slot]);
    return true;
}

/* Legacy AQD5 O(1) Layer Access (0..frames-1) */
static bool aqd5_get_layer(const Aqd5Index *idx, unsigned id,
                           const uint8_t **out_ptr, size_t *out_len) {
    if (!idx || !out_ptr || !out_len || id >= idx->frames) return false;
    if (idx->is_aqd6) {
        if (id == 0u) return aqd6_get_static(idx, 0u, false, out_ptr, out_len);
        if (id == 1u) return aqd6_get_static(idx, 0u, true, out_ptr, out_len);
        const unsigned spr_base = 2u + 2u * idx->backgrounds;
        if (id >= spr_base) {
            return aqd6_get_sprite(idx, 0u, id - spr_base, out_ptr, out_len, NULL, NULL);
        }
        return false;
    }
    if (id == 0u) {
        *out_ptr = idx->data + idx->off_static + 4u;
        *out_len = idx->static_bg_len;
        return true;
    }
    if (id == 1u) {
        *out_ptr = idx->data + idx->off_static + 4u + idx->static_bg_len;
        *out_len = idx->static_fg_len;
        return true;
    }
    const unsigned nb = idx->backgrounds;
    const unsigned spr_base = 2u + 2u * nb;
    Aqd5Cache *c = &g_aqd5_cache;

    if (id < spr_base) {
        const bool is_fg = (id >= 2u + nb);
        const unsigned back = is_fg ? (id - 2u - nb) : (id - 2u);
        const unsigned wk = idx->world_k;
        const unsigned wc = back / wk;
        const unsigned rem = nb - wc * wk;
        const unsigned m = rem < wk ? rem : wk;
        const unsigned item = (is_fg ? m : 0u) + (back % wk);

        if (c->world_src != idx->data || c->world_chunk != wc) {
            c->stat_world_misses++;
            c->world_src = NULL;
            const uint8_t *e = idx->data + idx->off_world_dir + (size_t)wc * AQD5_WORLD_ENTRY;
            uint32_t coff = aqd5_u32(e);
            unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
            int dn = aqd5_lz4_decode(idx->data + coff, clen, c->world_buf, rlen);
            if (dn != (int)rlen) return false;
            const unsigned n_items = 2u * m;
            uint32_t pos = n_items * 2u;
            for (unsigned i = 0; i < n_items; i++) {
                c->world_off[i] = (uint16_t)pos;
                pos += aqd5_u16(c->world_buf + i * 2u);
            }
            if (pos != rlen) return false;
            c->world_off[n_items] = (uint16_t)pos;
            c->world_items = (uint16_t)n_items;
            c->world_chunk = wc;
            c->world_src = idx->data;
        } else {
            c->stat_world_hits++;
        }
        if (item >= c->world_items) return false;
        *out_ptr = c->world_buf + c->world_off[item];
        *out_len = (size_t)(c->world_off[item + 1u] - c->world_off[item]);
        return true;
    }

    const unsigned s = id - spr_base;
    const uint8_t *me = idx->data + idx->off_spr_map + (size_t)s * AQD5_SPR_MAP_ENTRY;
    const unsigned sc = aqd5_u16(me), slot = aqd5_u16(me + 2);
    unsigned way;
    if (c->spr_src[0] == idx->data && c->spr_bank[0] == 0xFFu && c->spr_chunk[0] == sc) {
        way = 0u;
        c->spr_lru = 1u;
        c->stat_spr_hits++;
    } else if (c->spr_src[1] == idx->data && c->spr_bank[1] == 0xFFu && c->spr_chunk[1] == sc) {
        way = 1u;
        c->spr_lru = 0u;
        c->stat_spr_hits++;
    } else {
        c->stat_spr_misses++;
        way = c->spr_lru;
        c->spr_src[way] = NULL;
        const uint8_t *e = idx->data + idx->off_spr_dir + (size_t)sc * AQD5_SPR_ENTRY;
        uint32_t coff = aqd5_u32(e);
        unsigned clen = aqd5_u16(e + 4), rlen = aqd5_u16(e + 6);
        int dn = aqd5_lz4_decode(idx->data + coff, clen, c->spr_buf[way], rlen);
        if (dn != (int)rlen) return false;
        unsigned cnt = aqd5_u16(c->spr_buf[way]);
        if (!cnt || cnt > AQD5_SPR_SLOT_MAX || 2u + cnt * 2u > rlen) return false;
        uint32_t pos = 2u + cnt * 2u;
        for (unsigned i = 0; i < cnt; i++) {
            c->spr_off[way][i] = (uint16_t)pos;
            pos += aqd5_u16(c->spr_buf[way] + 2u + i * 2u);
        }
        if (pos != rlen) return false;
        c->spr_off[way][cnt] = (uint16_t)pos;
        c->spr_items[way] = (uint16_t)cnt;
        c->spr_bank[way] = 0xFFu;
        c->spr_chunk[way] = sc;
        c->spr_src[way] = idx->data;
        c->spr_lru = (uint8_t)(way ^ 1u);
    }
    if (slot >= c->spr_items[way]) return false;
    *out_ptr = c->spr_buf[way] + c->spr_off[way][slot];
    *out_len = (size_t)(c->spr_off[way][slot + 1u] - c->spr_off[way][slot]);
    return true;
}

/* O(log chunks + log C) Track Command Lookup (identical for AQD5 & AQD6!) */
static bool aqd5_find_cmd(const Aqd5Index *idx, unsigned track, unsigned tick,
                          Aqd5CmdView *out) {
    if (!idx || !out || track >= idx->tracks) return false;
    const uint8_t *te = aqd5_track_entry(idx, track);
    const unsigned fc = aqd5_u16(te), cc = aqd5_u16(te + 2);
    const unsigned dur = aqd5_u32(te + 4);
    if (tick >= dur) return false;

    unsigned clo = 0u, chi = cc;
    while (clo + 1u < chi) {
        unsigned mid = (clo + chi) >> 1;
        const uint8_t *ce = idx->data + idx->off_cmd_dir + (size_t)(fc + mid) * AQD5_CMD_ENTRY;
        if (aqd5_u16(ce + 6) > tick) chi = mid;
        else clo = mid;
    }

    const unsigned gchunk = fc + clo;
    const uint8_t *ce = idx->data + idx->off_cmd_dir + (size_t)gchunk * AQD5_CMD_ENTRY;
    const unsigned n_cmds = aqd5_u16(ce + 8);
    const unsigned has_prev = aqd5_u16(ce + 10);
    const unsigned m = n_cmds + has_prev;
    const bool use_small = (cc == 1u && n_cmds <= AQD5_CMD_SMALL_MAX);

    Aqd5Cache *c = &g_aqd5_cache;
    uint8_t *buf;
    if (use_small) {
        buf = c->cmd_small_buf;
        if (c->cmd_small_src != idx->data || c->cmd_small_chunk != gchunk) {
            c->stat_cmd_misses++;
            c->cmd_small_src = NULL;
            uint32_t coff = aqd5_u32(ce);
            unsigned clen = aqd5_u16(ce + 4);
            unsigned rlen = m * 8u;
            c->world_src = NULL;
            if (rlen > AQD5_WORLD_CAP) return false;
            int dn = aqd5_lz4_decode(idx->data + coff, clen, c->world_buf, rlen);
            if (dn != (int)rlen) return false;
            aqd5_untranspose_cmds(c->world_buf, buf, m);
            c->cmd_small_m = (uint16_t)m;
            c->cmd_small_has_prev = (uint8_t)has_prev;
            c->cmd_small_chunk = gchunk;
            c->cmd_small_src = idx->data;
        } else {
            c->stat_cmd_hits++;
        }
    } else {
        buf = c->cmd_main_buf;
        if (c->cmd_main_src != idx->data || c->cmd_main_chunk != gchunk) {
            c->stat_cmd_misses++;
            c->cmd_main_src = NULL;
            uint32_t coff = aqd5_u32(ce);
            unsigned clen = aqd5_u16(ce + 4);
            unsigned rlen = m * 8u;
            c->world_src = NULL;
            if (rlen > AQD5_WORLD_CAP) return false;
            int dn = aqd5_lz4_decode(idx->data + coff, clen, c->world_buf, rlen);
            if (dn != (int)rlen) return false;
            aqd5_untranspose_cmds(c->world_buf, buf, m);
            c->cmd_main_m = (uint16_t)m;
            c->cmd_main_has_prev = (uint8_t)has_prev;
            c->cmd_main_chunk = gchunk;
            c->cmd_main_src = idx->data;
        } else {
            c->stat_cmd_hits++;
        }
    }

    unsigned lo = has_prev, hi = has_prev + n_cmds;
    while (lo + 1u < hi) {
        unsigned mid = (lo + hi) >> 1;
        if (aqd5_u16(buf + (size_t)mid * 8u) > tick) hi = mid;
        else lo = mid;
    }

    const uint8_t *cur = buf + (size_t)lo * 8u;
    memcpy(out->cmd, cur, 8u);
    out->has_prev = (lo > 0u);
    if (lo > 0u) memcpy(out->prev, cur - 8u, 8u);
    if (lo + 1u < has_prev + n_cmds) {
        out->next_at = (uint16_t)aqd5_u16(cur + 8u);
    } else if (clo + 1u < cc) {
        const uint8_t *nce = idx->data + idx->off_cmd_dir + (size_t)(gchunk + 1u) * AQD5_CMD_ENTRY;
        out->next_at = (uint16_t)aqd5_u16(nce + 6);
    } else {
        out->next_at = (uint16_t)dur;
    }
    return true;
}

#endif /* AQD5_IMPLEMENTATION */
