#define AQD5_IMPLEMENTATION
#include "reef.h"
#include <string.h>

// AQD4 / AQD5 / AQD6：16 色，六层静/动分离 + 独立前景遮挡 + 独处/双人双投喂插播轨 + 实时脚步微沙。
// AQD6 在保持 100% 6-生态、11 轨与 4 首 BGM 完整不变的前提下：
//   - 动态水体与 6 种生态由纯 C99 矢量引擎 (reef_world.h) 按目标分辨率实时原生光栅化；
//   - 静态景物与 282 帧镜像去重紧致裁剪角色原生内置 50/60/70/满屏(480x480) 四档 1:1 像素库；
//   - 全链路采用 8-bit 调色板索引画布，PSRAM 带宽减半、零颜色查表，480x480 满屏锁定 24 FPS。
enum {
    WIDTH = 300, HEIGHT = 308, STRIDE = 480, PIXELS = WIDTH * HEIGHT,
    HEADER = 48, DIR = 16
};
static const uint32_t FEED_SOLO_TAG = 0xFEED0001u;
static const uint32_t FEED_DUO_TAG  = 0xFEED0002u;

static unsigned u16(const uint8_t *b) { return b[0] | ((unsigned)b[1] << 8); }
static uint32_t u32(const uint8_t *b) { return u16(b) | ((uint32_t)u16(b + 2) << 16); }
static const uint8_t *entry(const ReefPlayer *p, unsigned k) {
    return p->data + ((p->is_aqd5 || p->is_aqd6) ? AQD5_HEADER_SIZE : HEADER) + k * DIR;
}

unsigned reef_length(const ReefPlayer *p, unsigned k) {
    return p && k < p->tracks ? u32(entry(p, k) + 4) : 0;
}

bool reef_layer_bytes(const ReefPlayer *p, unsigned id, const uint8_t **ptr, size_t *len) {
    if (!p || !p->data || !ptr || !len || id >= p->frames) return false;
    if (p->is_aqd5 || p->is_aqd6) return aqd5_get_layer(&p->aqd5, id, ptr, len);
    const uint8_t *at = entry(p, p->tracks) + id * 4;
    size_t start = u32(at), end = u32(at + 4);
    if (end <= start || end > p->size) return false;
    *ptr = p->data + start;
    *len = end - start;
    return true;
}

bool reef_sprite_bounds(const ReefPlayer *p, unsigned sprite_id,
                        int16_t left[308], int16_t right[308], int16_t *minx, int16_t *maxx) {
    if (!p || !left || !right || !minx || !maxx) return false;
    const unsigned spr_base = 2u + 2u * p->backgrounds;
    const unsigned n_sprites = p->frames - spr_base;
    if (!sprite_id || sprite_id > n_sprites) return false;
    *minx = 500; *maxx = -500;
    for (int y = 0; y < HEIGHT; y++) { left[y] = 500; right[y] = -500; }

    if (p->is_aqd6) {
        int b0 = aqd6_find_bank(&p->aqd5, 50u);
        if (b0 < 0) b0 = 0;
        const Aqd6Bank *bk = &p->aqd5.banks[b0];
        if (bk->width != WIDTH || bk->height != HEIGHT) return false;
        const uint8_t *src = NULL;
        size_t slen = 0;
        bool mirror = false, is_guest = false;
        if (!aqd6_get_sprite(&p->aqd5, (unsigned)b0, sprite_id - 1u, &src, &slen, &mirror, &is_guest))
            return false;
        if (slen < 8u) return false;
        unsigned x0 = u16(src), y0 = u16(src + 2), bw = u16(src + 4), bh = u16(src + 6);
        if (x0 + bw > WIDTH || y0 + bh > HEIGHT) return false;
        const int axis = (WIDTH - 1) + (is_guest ? (int)bk->guest_flip_shift : 0);
        const uint8_t *b = src + 8u, *limit = src + slen;
        unsigned pos = 0, box_px = bw * bh;
        while (b < limit) {
            unsigned c = *b++;
            if (c < 122u) {
                if (!c) {
                    if (limit - b < 2) return false;
                    c = u16(b); b += 2;
                }
                if (!c || c > box_px - pos) return false;
                pos += c;
                continue;
            }
            unsigned run = c < 128u ? 2u : (c < 240u ? (c - 128u) % 7u + 1u : c - 239u);
            if (run > box_px - pos) return false;
            while (run--) {
                unsigned ry = pos / bw, rx = pos % bw;
                pos++;
                int y = (int)(y0 + ry);
                int px = (int)(x0 + rx);
                if (mirror) px = axis - px;
                int rel = px - 150;
                if (rel < left[y]) left[y] = (int16_t)rel;
                if (rel > right[y]) right[y] = (int16_t)rel;
                if (rel < *minx) *minx = (int16_t)rel;
                if (rel > *maxx) *maxx = (int16_t)rel;
            }
        }
        return pos == box_px;
    }

    const uint8_t *src = NULL;
    size_t slen = 0;
    if (!reef_layer_bytes(p, spr_base + sprite_id - 1u, &src, &slen)) return false;
    size_t a = 0;
    unsigned pos = 0;
    while (a < slen) {
        unsigned c = src[a++];
        if (c < 122u) {
            if (!c) {
                if (a + 2u > slen) return false;
                c = u16(src + a); a += 2u;
            }
            if (!c || c > PIXELS - pos) return false;
            pos += c;
            continue;
        }
        unsigned run = c < 128u ? 2u : (c < 240u ? (c - 128u) % 7u + 1u : c - 239u);
        if (run > PIXELS - pos) return false;
        while (run--) {
            int y = (int)(pos / WIDTH), rel = (int)(pos % WIDTH) - 150;
            pos++;
            if (rel < left[y]) left[y] = (int16_t)rel;
            if (rel > right[y]) right[y] = (int16_t)rel;
            if (rel < *minx) *minx = (int16_t)rel;
            if (rel > *maxx) *maxx = (int16_t)rel;
        }
    }
    return pos == PIXELS;
}

// 前 11 位是图层号，高 5 位是离线逐行检查过的起始时机。不能将一个姿态截成两半。
enum {
    LAYER_MASK = 0x07ff, FULL = 0x0800, HERO = 0x1000, LOOK = 0x2000,
    CHEER = 0x4000, CLAP = 0x8000, NO_CUE = 255
};

void reef_trigger_feed(ReefPlayer *p) {
    if (!p) return;
    if (p->pet_mode && p->is_aqd6) {
        if (!p->pet.feed_active) p->feed_pending = true;
        return;
    }
    if (p->feed_track && !p->feeding) p->feed_pending = true;
}

void reef_trigger_tap(ReefPlayer *p, unsigned x, unsigned y) {
    if (!p || !p->cycle) return;
    if (x < 18) x = 18;
    if (x > WIDTH - 19) x = WIDTH - 19;
    if (y < 26) y = 26;
    if (y > HEIGHT - 28) y = HEIGHT - 28;
    p->tap_at = p->cursor;
    p->tap_x = (uint8_t)x;
    p->tap_y = (uint8_t)y;
    p->tapping = true;
    if (p->pet_mode && p->is_aqd6) pet_on_tap(&p->pet, p->tap_x, p->tap_y);
}

static unsigned locate(const ReefPlayer *p, unsigned *tick) {
    unsigned k = 1;
    while (*tick >= reef_length(p, k)) {
        *tick -= reef_length(p, k);
        k = (k + 1) % p->loop_tracks;
    }
    return k;
}

static bool command_view(const ReefPlayer *p, unsigned track, unsigned tick, Aqd5CmdView *out) {
    if (p->is_aqd5 || p->is_aqd6) return aqd5_find_cmd(&p->aqd5, track, tick, out);
    const uint8_t *e = entry(p, track), *cmd = p->data + u32(e);
    unsigned cnt = u32(e + 8);
    unsigned lo = 0, hi = cnt;
    while (lo + 1 < hi) {
        unsigned mid = (lo + hi) / 2;
        if (u16(cmd + 8 * mid) > tick) hi = mid;
        else lo = mid;
    }
    const uint8_t *cur = cmd + lo * 8;
    memcpy(out->cmd, cur, 8);
    out->has_prev = (lo > 0);
    if (lo > 0) memcpy(out->prev, cur - 8, 8);
    out->next_at = (uint16_t)(lo + 1 < cnt ? u16(cur + 8) : reef_length(p, track));
    return true;
}

static int direction_v(unsigned tick, const Aqd5CmdView *v) {
    if (!v->has_prev || tick - u16(v->cmd) > 2) return 0;
    return (v->cmd[6] > v->prev[6]) - (v->cmd[6] < v->prev[6]);
}

static bool ordinary_view(const ReefPlayer *p, unsigned time, Aqd5CmdView *out) {
    unsigned tick = time % p->cycle;
    unsigned track = locate(p, &tick);
    return command_view(p, track, tick, out);
}

static uint8_t window_at(const ReefPlayer *p, unsigned start, unsigned first, unsigned last,
                         unsigned flag) {
    for (unsigned age = first; age <= last;) {
        unsigned tick = (start + age) % p->cycle;
        unsigned k = locate(p, &tick);
        Aqd5CmdView v;
        if (!command_view(p, k, tick, &v)) return NO_CUE;
        if (u16(v.cmd + 2) & flag) return (uint8_t)age;
        age += (unsigned)v.next_at - tick;
    }
    return NO_CUE;
}

static unsigned later(uint8_t start, unsigned length, unsigned earliest) {
    if (start == NO_CUE || start + length < earliest) return earliest;
    return start + length;
}

bool reef_plan_feed(ReefPlayer *p, unsigned start, ReefFeed *f) {
    if (!p || !f || !p->feed_track || start >= p->cycle) return false;
    Aqd5CmdView first;
    if (!ordinary_view(p, start, &first)) return false;
    const bool duo = p->feed_duo_track && (u16(first.cmd + 4) & LAYER_MASK) != 0;
    *f = (ReefFeed){.at = start, .track = duo ? p->feed_duo_track : p->feed_track,
                    .home_x = first.cmd[6], .guest_x = first.cmd[7],
                    .whole = (u16(first.cmd + 2) & FULL) != 0,
                    .look = NO_CUE, .nod = NO_CUE, .up = NO_CUE, .cheer = NO_CUE, .clap = NO_CUE};
    if (!f->whole) {
        f->look = window_at(p, start, 3, 73, HERO);
        f->nod = window_at(p, start, later(f->look, 34, 104), 175, HERO);
        if (duo) {
            f->up = window_at(p, start, 4, 31, LOOK);
            f->cheer = window_at(p, start, later(f->up, 22, 29), 66, CHEER);
            f->clap = window_at(p, start, later(f->cheer, 62, 96), 156, CLAP);
        }
    }
    static const unsigned land[2][3] = {{94,110,126}, {90,104,118}};
    for (unsigned i = 0; i < 3; i++) {
        unsigned age = land[duo][i];
        Aqd5CmdView pose;
        if (!(f->whole ? command_view(p, f->track, age, &pose) : ordinary_view(p, start + age, &pose)))
            return false;
        int offset = f->whole ? (int)f->home_x - 99 : 0;
        f->landing[i] = (int)pose.cmd[6] + offset;
    }
    return true;
}

static bool during(unsigned t, uint8_t at, unsigned duration) {
    return at != NO_CUE && t >= at && t - at < duration;
}

static bool react(const ReefPlayer *p, const ReefFeed *f, unsigned age, ReefPose *pose) {
    const unsigned k = f->track;
    Aqd5CmdView v;
    if (f->whole) {
        if (!command_view(p, k, age, &v)) return false;
        pose->hero = u16(v.cmd + 2) & LAYER_MASK;
        pose->x = (int)v.cmd[6] + (int)f->home_x - 99;
        pose->guest = u16(v.cmd + 4) & LAYER_MASK;
        pose->gx = f->guest_x;
        pose->dir = direction_v(age, &v);
        if (age > 0u && age + 1u < reef_length(p, k))
            pose->thought = (uint8_t)(u16(v.cmd + 4) >> 11);
        return true;
    }
    if (during(age, f->look, 24)) {
        if (!command_view(p, k, 2 * (age - f->look), &v)) return false;
        pose->hero = u16(v.cmd + 2) & LAYER_MASK;
    } else if (during(age, f->nod, 24)) {
        if (!command_view(p, k, 110 + (age - f->nod) * 28 / 23, &v)) return false;
        pose->hero = u16(v.cmd + 2) & LAYER_MASK;
    }
    if (during(age, f->up, 19) && age > f->up && age < (unsigned)f->up + 18) {
        const unsigned sample = (age == (unsigned)f->up + 1 || age == (unsigned)f->up + 17) ? 3 : 4;
        if (!command_view(p, k, sample, &v)) return false;
        pose->guest = u16(v.cmd + 4) & LAYER_MASK;
    } else if (during(age, f->cheer, 58)) {
        if (!command_view(p, k, 32 + age - f->cheer, &v)) return false;
        pose->guest = u16(v.cmd + 4) & LAYER_MASK;
    } else if (during(age, f->clap, 28)) {
        if (!command_view(p, k, 91 + age - f->clap, &v)) return false;
        pose->guest = u16(v.cmd + 4) & LAYER_MASK;
    }
    return true;
}

bool reef_pose(const ReefPlayer *p, unsigned k, unsigned tick, const ReefFeed *f, unsigned age, ReefPose *pose) {
    if (!p || !pose || tick >= reef_length(p,k)) return false;
    Aqd5CmdView v;
    if (!command_view(p, k, tick, &v)) return false;
    const unsigned nb = p->backgrounds;
    const unsigned length = reef_length(p,k), periods = (length + nb / 2) / nb;
    unsigned back = tick % nb;
    if (length > nb && periods > 1 && tick >= nb)
        back = ((uint64_t)(tick - nb) * ((periods - 1) * nb) / (length - nb)) % nb;
    *pose = (ReefPose){.hero=u16(v.cmd+2)&LAYER_MASK, .guest=u16(v.cmd+4)&LAYER_MASK, .x=v.cmd[6], .gx=v.cmd[7],
                       .dir=direction_v(tick, &v), .back=back, .thought=(uint8_t)(u16(v.cmd+4)>>11)};
    if (f) {
        if (k >= p->loop_tracks || age >= reef_length(p, f->track)) return false;
        if (!react(p, f, age, pose)) return false;
    }
    return true;
}

static bool init_aqd56(ReefPlayer *p, const uint8_t *data, size_t size) {
    Aqd5Index idx;
    if (!aqd5_parse(&idx, data, size)) return false;
    unsigned nt = idx.tracks;
    unsigned feed_track = 0, feed_duo_track = 0, loop_tracks = nt;
    while (loop_tracks > 2) {
        uint32_t tag = u32(data + AQD5_HEADER_SIZE + DIR * (loop_tracks - 1) + 12);
        if (tag == FEED_DUO_TAG && !feed_duo_track) {
            feed_duo_track = loop_tracks - 1;
            loop_tracks--;
        } else if (tag == FEED_SOLO_TAG && !feed_track) {
            feed_track = loop_tracks - 1;
            loop_tracks--;
        } else {
            break;
        }
    }
    unsigned total = 0;
    for (unsigned k = 0; k < loop_tracks; k++)
        total += u32(data + AQD5_HEADER_SIZE + DIR * k + 4);
    if (!total || !feed_track || !feed_duo_track ||
        u32(data + AQD5_HEADER_SIZE + feed_track * DIR + 4) != 235 ||
        u32(data + AQD5_HEADER_SIZE + feed_duo_track * DIR + 4) != 235)
        return false;
    *p = (ReefPlayer){
        .data = data, .size = size, .frames = idx.frames, .tracks = nt, .loop_tracks = loop_tracks,
        .backgrounds = idx.backgrounds, .cycle = total, .action = 1,
        .feed_track = feed_track, .feed_duo_track = feed_duo_track,
        .is_aqd5 = !idx.is_aqd6, .is_aqd6 = idx.is_aqd6, .pet_mode = idx.is_aqd6, .aqd5 = idx,
    };
    for (unsigned i = 0; i < 16; i++) {
        p->base_color[i] = idx.palette[i];
        p->color[i] = idx.palette[i];
    }
    p->theme = 0;
    pet_init(&p->pet, 0x20261228u);
    aqd5_cache_reset();
    return true;
}

bool reef_init(ReefPlayer *p, const uint8_t *data, size_t size) {
    if (!p || !data || size < HEADER || size > AQD_MAX_BYTES) return false;
    if (memcmp(data, "AQD5", 4) == 0 || memcmp(data, "AQD6", 4) == 0)
        return init_aqd56(p, data, size);
    if (memcmp(data, "AQD4", 4) ||
        u16(data + 4) != WIDTH || u16(data + 6) != HEIGHT || u16(data + 8) != REEF_FPS)
        return false;
    unsigned nt = u16(data + 10), n = u16(data + 12), nb = u16(data + 14);
    unsigned sprite_base = 2 + 2 * nb;
    size_t base = HEADER + DIR * nt, first = base + 4 * (size_t)(n + 1);
    if (nt < 2 || nt > 64 || !nb || sprite_base >= n || first >= size || u32(data + base) != first)
        return false;
    unsigned n_sprites = n - sprite_base;
    if (n_sprites > LAYER_MASK) return false;
    size_t off = first;
    for (unsigned k = 1; k <= n; k++) {
        size_t next = u32(data + base + 4 * k);
        if (next <= off || next > size) return false;
        off = next;
    }
    unsigned feed_track = 0, feed_duo_track = 0, loop_tracks = nt;
    while (loop_tracks > 2) {
        uint32_t tag = u32(data + HEADER + DIR * (loop_tracks - 1) + 12);
        if (tag == FEED_DUO_TAG && !feed_duo_track) {
            feed_duo_track = loop_tracks - 1;
            loop_tracks--;
        } else if (tag == FEED_SOLO_TAG && !feed_track) {
            feed_track = loop_tracks - 1;
            loop_tracks--;
        } else {
            break;
        }
    }
    unsigned total = 0;
    for (unsigned k = 0; k < nt; k++) {
        const uint8_t *e = data + HEADER + DIR * k;
        unsigned duration = u32(e + 4), count = u32(e + 8);
        if (u32(e) != off || !duration || duration > 65535 || !count || count > duration ||
            count > (size - off) / 8)
            return false;
        unsigned prev = 0;
        for (unsigned j = 0; j < count; j++, off += 8) {
            unsigned at = u16(data + off), hero = u16(data + off + 2) & LAYER_MASK, guest = u16(data + off + 4) & LAYER_MASK;
            if ((j ? at <= prev : at != 0) || at >= duration || !hero || hero > n_sprites ||
                guest > n_sprites)
                return false;
            prev = at;
        }
        if (k < loop_tracks) total += duration;
    }
    if (off != size || !total || !feed_track || !feed_duo_track ||
        u32(data+HEADER+feed_track*DIR+4)!=235 || u32(data+HEADER+feed_duo_track*DIR+4)!=235)
        return false;
    *p = (ReefPlayer){
        .data = data, .size = size, .frames = n, .tracks = nt, .loop_tracks = loop_tracks,
        .backgrounds = nb, .cycle = total, .action = 1,
        .feed_track = feed_track, .feed_duo_track = feed_duo_track,
    };
    for (unsigned i = 0; i < 16; i++) {
        p->base_color[i] = u16(data + 16 + 2 * i);
        p->color[i] = p->base_color[i];
    }
    p->theme = 0;
    return true;
}

void reef_set_theme(ReefPlayer *p, unsigned theme) {
    if (!p) return;
    static const uint16_t night_pal[16] = {
        0x19cc, 0x33ea, 0x4df0, 0x2db4, 0x0969, 0x0a90, 0x13b4, 0x82d0,
        0x557f, 0xde27, 0x9405, 0xdba6, 0x8a45, 0xd98a, 0x8127, 0x2bd6
    };
    static const uint16_t coral_pal[16] = {
        0x3b8d, 0x44ed, 0x6773, 0x3ed8, 0x1a8b, 0x1c70, 0x36b5, 0xec94,
        0x777e, 0xff49, 0xb4e6, 0xfce8, 0xab26, 0xfacc, 0xa1a8, 0x5e38
    };
    /* 1.4.1 Theme 3: Prism Super-Bright (high-luma vivid holographic neon for 45 deg prism!) */
    static const uint16_t vivid_pal[16] = {
        0x45db, 0x5f13, 0x7ff7, 0x57fe, 0x2cf8, 0x365d, 0x5fbd, 0xfd98,
        0xafff, 0xffed, 0xff0a, 0xfdca, 0xec88, 0xfb6f, 0xda8c, 0x873f
    };
    p->theme = theme <= 3 ? theme : 0;
    if (p->theme == 1) {
        memcpy(p->color, night_pal, sizeof(p->color));
    } else if (p->theme == 2) {
        memcpy(p->color, coral_pal, sizeof(p->color));
        p->color[1] = p->base_color[1]; p->color[2] = p->base_color[2]; p->color[3] = p->base_color[3];
        for (unsigned i = 9; i <= 14; i++) p->color[i] = p->base_color[i];
    } else if (p->theme == 3) {
        memcpy(p->color, vivid_pal, sizeof(p->color));
    } else {
        memcpy(p->color, p->base_color, sizeof(p->color));
    }
}

unsigned reef_theme_for_hour(unsigned hour) {
    unsigned h = hour % 24u;
    if (h >= 6u && h < 17u) return 0u;
    if (h == 5u || (h >= 17u && h < 21u)) return 2u;
    return 1u;
}

void reef_set_thoughts(ReefPlayer *p, bool enabled) {
    if (p) p->hide_thoughts = !enabled;
}

void reef_set_pet_mode(ReefPlayer *p, bool enabled) {
    if (!p) return;
    p->pet_mode = enabled && p->is_aqd6;
    if (p->pet_mode && !p->pet.seeded) pet_init(&p->pet, 0x20261228u);
}

void reef_pet_seed(ReefPlayer *p, uint32_t seed) {
    if (!p) return;
    bool keep_bgm = p->bgm_on;
    pet_init(&p->pet, seed);
    if (keep_bgm) pet_set_bgm(&p->pet, true);
}

void reef_set_bgm_playing(ReefPlayer *p, bool playing) {
    if (!p) return;
    p->bgm_on = playing;
    if (p->pet_mode && p->is_aqd6) {
        pet_set_bgm(&p->pet, playing);
    }
}

void reef_start_boot_anim(ReefPlayer *p) {
    if (!p) return;
    p->trans_mode = REEF_TRANS_BOOT;
    p->trans_frame = 0u;
    p->shutdown_done = false;
    p->hold_cue = false;
    p->moon_pre_risen = false;
    if (p->pet_mode && p->is_aqd6) {
        /* Plankton waits off-stage left during giant wave sweep, then strides boldly in! */
        p->pet.pk.x = -26.0f;
        p->pet.pk.target_x = 128.0f;
        p->pet.pk.vx = 0.0f;
        p->pet.pk.face = 1;
        p->pet.pk.want_face = 1;
        p->pet.pk.clip = PCLIP_NONE;
        p->pet.pk.clip_tick = 0u;
        p->pet.pk.walk_tick = 0u;
        p->pet.pk.action = ACT_REST;
        p->pet.pk.state = PET_DRIFT;
        p->pet.pk.beat = BEAT_EXECUTE;
        p->pet.pk.state_timer = 64u;
        p->pet.pk.fidget_cd = 64u;
        p->pet.pk.yawn_ticks = 0u;
        p->pet.pk.whistle_ticks = 0u;
        p->pet.pk.mouth_timer = 0u;
        p->pet.pk.nap_stage = 0u;
        p->pet.pk.sleep_pop_age = 0u;
        p->pet.holo_burst_age = 0u;
        p->pet.pk.attn_mode = ATTN_VIEWER;
        p->pet.pk.tgt_ant_l = 0.96f;
        p->pet.pk.tgt_ant_r = 0.96f;
        p->pet.pk.tgt_brow_lift = 1.2f;
        p->pet.pk.tgt_lid_top = 0.0f;
        p->pet.pk.tgt_lid_bot = 0.16f;
        p->pet.pk.sprite_id = CLIP_PK_HOME_R;
        p->pet.pk.sprite_flip = false;
        p->pet.pk.face_rig_ok = false;
        p->pet.th_code = 0u;
        if (p->pet.sb_presence == SB_HERE) {
            p->pet.sb.nap_stage = 0u;
            p->pet.sb.sleep_pop_age = 0u;
            p->pet.sb.attn_mode = ATTN_VIEWER;
            p->pet.sb.tgt_lid_bot = 0.30f;
            p->pet.sb.fidget_cd = 64u;
            if (p->pet.sb.state_timer < 64u) p->pet.sb.state_timer = 64u;
        }
    }
}

void reef_start_shutdown_anim(ReefPlayer *p) {
    if (!p) return;
    p->moon_pre_risen = p->hold_cue;
    p->hold_cue = false;
    p->trans_mode = REEF_TRANS_SHUTDOWN;
    p->trans_frame = 0u;
    p->shutdown_done = false;
    if (p->pet_mode && p->is_aqd6) {
        if (p->pet.pk.x < 44.0f || p->pet.pk.x > 256.0f) p->pet.pk.x = 128.0f;
        p->pet.pk.vx = 0.0f;
        p->pet.pk.clip = PCLIP_NONE;
        p->pet.pk.sprite_id = p->pet.pk.face > 0 ? CLIP_PK_HOME_R : CLIP_PK_HOME_L;
        p->pet.pk.sprite_flip = false;
        p->pet.pk.is_breath = false;
        p->pet.pk.face_rig_ok = true;
        p->pet.pk.attn_mode = ATTN_VIEWER;
        p->pet.pk.tgt_lid_top = 0.72f;
        p->pet.pk.tgt_lid_bot = 0.24f;
        p->pet.pk.tgt_ant_l = -0.84f;
        p->pet.pk.tgt_ant_r = -0.82f;
        p->pet.pk.tgt_brow_lift = -0.45f;
        p->pet.pk.yawn_ticks = 0u;
        p->pet.pk.whistle_ticks = 0u;
        p->pet.pk.mouth_timer = 0u;
        p->pet.pk.nap_stage = 0u;
        p->pet.pk.sleep_pop_age = 0u;
        p->pet.holo_burst_age = 0u;
        p->pet.th_code = 0u;
        if (p->pet.sb_presence == SB_HERE) {
            p->pet.sb.vx = 0.0f;
            p->pet.sb.clip = PCLIP_NONE;
            p->pet.sb.nap_stage = 0u;
            p->pet.sb.sleep_pop_age = 0u;
            p->pet.sb.sprite_id = p->pet.sb.face > 0 ? CLIP_SB_HOME_R : CLIP_SB_HOME_L;
            p->pet.sb.sprite_flip = false;
            p->pet.sb.is_breath = false;
            p->pet.sb.face_rig_ok = true;
            p->pet.sb.attn_mode = ATTN_VIEWER;
            p->pet.sb.tgt_lid_top = 0.72f;
            p->pet.sb.tgt_lid_bot = 0.28f;
            p->pet.sb.yawn_ticks = 0u;
            p->pet.sb.blow_ticks = 0u;
            p->pet.sb.mouth_timer = 0u;
        }
    }
}

void reef_set_hold_cue(ReefPlayer *p, bool active) {
    if (!p) return;
    if (active && !p->hold_cue) p->hold_cue_tick = 0u;
    p->hold_cue = active;
}

void reef_wake_resume(ReefPlayer *p) {
    if (!p) return;
    p->hold_cue = false;
    p->moon_pre_risen = false;
    if (p->trans_mode == REEF_TRANS_NONE) return;
    /* Clear leftover shutdown/boot transition (e.g. waking after web shutdown preview)
     * without disturbing the live aquarium pet state! */
    p->trans_mode = REEF_TRANS_NONE;
    p->trans_frame = 0u;
    p->shutdown_done = false;
    if (p->pet_mode && p->is_aqd6) {
        if (p->pet.pk.x < 44.0f || p->pet.pk.x > 256.0f) p->pet.pk.x = 128.0f;
        p->pet.pk.tgt_lid_top = 0.0f;
        p->pet.pk.tgt_lid_bot = 0.0f;
        p->pet.pk.tgt_ant_l = 0.15f;
        p->pet.pk.tgt_ant_r = 0.15f;
        p->pet.pk.face_rig.lid_top = 0.0f;
        p->pet.pk.face_rig.lid_bot = 0.0f;
        p->pet.pk.face_rig.mouth_mode = RW_MOUTH_NEUTRAL;
        p->pet.pk.face_rig.mouth_open = 0.0f;
        if (p->pet.sb_presence == SB_HERE) {
            p->pet.sb.tgt_lid_top = 0.0f;
            p->pet.sb.tgt_lid_bot = 0.0f;
            p->pet.sb.face_rig.lid_top = 0.0f;
            p->pet.sb.face_rig.lid_bot = 0.0f;
        }
    }
}

void reef_notify_audio_cue(ReefPlayer *p, bool unmuted_or_skip) {
    if (!p || !p->pet_mode || !p->is_aqd6 || p->trans_mode != REEF_TRANS_NONE) return;
    if (unmuted_or_skip) {
        if (p->pet.pk.nap_stage > 0u) pet_wake_actor(&p->pet, &p->pet.pk, true, true, p->pet.pk.x + 18.0f, 68.0f);
        if (p->pet.sb.nap_stage > 0u) pet_wake_actor(&p->pet, &p->pet.sb, false, true, p->pet.sb.x - 18.0f, 68.0f);
        p->pet.pk.attn_mode = ATTN_VIEWER;
        p->pet.pk.tgt_ant_l = 0.90f;
        p->pet.pk.tgt_ant_r = 0.90f;
        pet_set_mouth(&p->pet.pk, RW_MOUTH_SMUG, 16u);
        pet_emit_thought(&p->pet, (p->pet.sb_presence == SB_HERE) ? RW_TH_SB_NOTE : RW_TH_PK_NOTE,
                         22u, 0u, 0u, true);
    } else {
        p->pet.pk.attn_mode = ATTN_VIEWER;
        p->pet.pk.tgt_ant_l = -0.35f;
        p->pet.pk.tgt_ant_r = -0.35f;
        pet_trigger_blink(&p->pet.pk, false, &p->pet);
        pet_emit_thought(&p->pet, RW_TH_PK_DOTS, 20u, 0u, 0u, true);
    }
}

bool reef_shutdown_done(const ReefPlayer *p) {
    return p ? p->shutdown_done : true;
}

uint8_t reef_trans_mode(const ReefPlayer *p) {
    return p ? p->trans_mode : REEF_TRANS_NONE;
}

uint8_t reef_trans_frame(const ReefPlayer *p) {
    return p ? p->trans_frame : 0u;
}

/* ---- Fast 8-bit Canvas Paint Routines (0 = black/occlusion, 1..16 = palette 0..15) ---- */

static const uint8_t RLE_PAIRS[6][2] = {
    {163, 156}, {156, 163}, {156, 170}, {170, 156}, {170, 163}, {163, 170}
};

/* Legacy AQD4/AQD5 300x308 scaled paint onto 8-bit canvas */
static bool paint_scaled_idx(const ReefPlayer *p, uint8_t *dst, unsigned id, int dx) {
    const uint8_t *b = NULL;
    size_t blen = 0;
    if (!reef_layer_bytes(p, id, &b, &blen)) return false;
    const uint8_t *limit = b + blen;
    unsigned pos = 0, extra = 0;
    while (b < limit || extra) {
        unsigned c = extra ? extra : *b++;
        extra = 0;
        if (c >= 122u && c < 128u) {
            extra = RLE_PAIRS[c - 122u][1];
            c = RLE_PAIRS[c - 122u][0];
        }
        if (c < 128u) {
            if (!c) {
                if (limit - b < 2) return false;
                c = u16(b);
                b += 2;
            }
            if (!c || c > PIXELS - pos) return false;
            pos += c;
            continue;
        }
        unsigned len = c >= 240u ? c - 239u : (c - 128u) % 7u + 1u;
        if (len > PIXELS - pos) return false;
        uint8_t code = c >= 240u ? 0u : (uint8_t)((c - 128u) / 7u + 1u);
        while (len) {
            unsigned row = pos / WIDTH, x = pos % WIDTH;
            unsigned take = len < WIDTH - x ? len : WIDTH - x;
            int lo = (int)x + dx, hi = lo + (int)take;
            if (lo < 0) lo = 0;
            if (hi > WIDTH) hi = WIDTH;
            if (hi > lo) {
                unsigned x0 = p->x[lo], x1 = p->x[hi];
                size_t span = (size_t)(x1 - x0);
                for (unsigned y = p->y[row]; y < p->y[row + 1]; y++) {
                    memset(dst + y * STRIDE + x0, code, span);
                }
            }
            len -= take;
            pos += take;
        }
    }
    return pos == PIXELS;
}

/* Native AQD6 full-WxH RLE paint (for native static_bg / static_fg, zero scaling!) */
static bool paint_native_full_idx(uint8_t *dst, unsigned W, unsigned H,
                                  const uint8_t *b, size_t blen) {
    const uint8_t *limit = b + blen;
    const unsigned total = W * H;
    unsigned pos = 0, extra = 0;
    while (b < limit || extra) {
        unsigned c = extra ? extra : *b++;
        extra = 0;
        if (c >= 122u && c < 128u) {
            extra = RLE_PAIRS[c - 122u][1];
            c = RLE_PAIRS[c - 122u][0];
        }
        if (c < 128u) {
            if (!c) {
                if (limit - b < 2) return false;
                c = u16(b);
                b += 2;
            }
            if (!c || c > total - pos) return false;
            pos += c;
            continue;
        }
        unsigned len = c >= 240u ? c - 239u : (c - 128u) % 7u + 1u;
        if (len > total - pos) return false;
        uint8_t code = c >= 240u ? 0u : (uint8_t)((c - 128u) / 7u + 1u);
        while (len) {
            unsigned row = pos / W, x = pos % W;
            unsigned take = len < W - x ? len : W - x;
            memset(dst + row * STRIDE + x, code, take);
            len -= take;
            pos += take;
        }
    }
    return pos == total;
}

/* Native AQD6 tight-bbox RLE sprite paint with exact on-the-fly horizontal mirror & optional top-row clip! */
static bool paint_native_sprite_idx(const ReefPlayer *p, uint8_t *dst, unsigned bank,
                                    unsigned sprite_idx, int dx_logical,
                                    bool extra_flip, unsigned clip_top_px) {
    const Aqd6Bank *bk = &p->aqd5.banks[bank];
    const unsigned W = bk->width, H = bk->height;
    const uint8_t *src = NULL;
    size_t slen = 0;
    bool mirror = false, is_guest = false;
    if (!aqd6_get_sprite(&p->aqd5, bank, sprite_idx, &src, &slen, &mirror, &is_guest))
        return false;
    mirror = (mirror != extra_flip);
    if (slen < 8u) return false;
    const unsigned x0 = u16(src), y0 = u16(src + 2), bw = u16(src + 4), bh = u16(src + 6);
    if (!bw || !bh) return slen == 8u;
    if (x0 + bw > W || y0 + bh > H) return false;

    const int dx_px = (dx_logical * (int)W + (dx_logical >= 0 ? 150 : -150)) / 300;
    const int axis = (int)(W - 1u) + (is_guest ? (int)bk->guest_flip_shift : 0);
    const uint8_t *b = src + 8u, *limit = src + slen;
    const unsigned box_px = bw * bh;
    unsigned pos = 0, extra = 0;
    while (b < limit || extra) {
        unsigned c = extra ? extra : *b++;
        extra = 0;
        if (c >= 122u && c < 128u) {
            extra = RLE_PAIRS[c - 122u][1];
            c = RLE_PAIRS[c - 122u][0];
        }
        if (c < 128u) {
            if (!c) {
                if (limit - b < 2) return false;
                c = u16(b);
                b += 2;
            }
            if (!c || c > box_px - pos) return false;
            pos += c;
            continue;
        }
        unsigned len = c >= 240u ? c - 239u : (c - 128u) % 7u + 1u;
        if (len > box_px - pos) return false;
        uint8_t code = c >= 240u ? 0u : (uint8_t)((c - 128u) / 7u + 1u);
        while (len) {
            unsigned ry = pos / bw, rx = pos % bw;
            unsigned take = len < bw - rx ? len : bw - rx;
            if (y0 + ry >= clip_top_px) {
                int lo, hi;
                if (!mirror) {
                    lo = (int)(x0 + rx) + dx_px;
                    hi = lo + (int)take;
                } else {
                    hi = axis - (int)(x0 + rx) + dx_px + 1;
                    lo = hi - (int)take;
                }
                if (lo < 0) lo = 0;
                if (hi > (int)W) hi = (int)W;
                if (hi > lo) {
                    memset(dst + (y0 + ry) * STRIDE + lo, code, (size_t)(hi - lo));
                }
            }
            len -= take;
            pos += take;
        }
    }
    return pos == box_px;
}

/* ---- Micro-Physics Helpers (8-bit canvas, scales cleanly to 50/60/70/480x480) ---- */

static inline void put_dot_idx(const ReefPlayer *p, uint8_t *dst, int lx, int ly, uint8_t code) {
    if (lx < 0 || lx >= WIDTH || ly < 0 || ly >= HEIGHT) return;
    unsigned x0 = p->x[lx], x1 = p->x[lx + 1];
    size_t span = (size_t)(x1 - x0);
    for (unsigned y = p->y[ly]; y < p->y[ly + 1]; y++) {
        memset(dst + y * STRIDE + x0, code, span);
    }
}

static void draw_foot_dust(const ReefPlayer *p, uint8_t *dst, int ax, int ay, int dir, unsigned tick) {
    const unsigned ph = tick % 6u;
    const uint8_t c1 = 16u; /* slot 15: #4aaacd */
    const uint8_t c2 = 1u;  /* slot 0:  #295d73 */
    int x1 = ax - dir * (6 + (int)ph);
    int y1 = ay - (int)(ph < 3u ? ph : 5u - ph);
    int x2 = ax - dir * (9 + (int)((ph + 3u) % 6u));
    int y2 = ay + 2 - (int)((ph + 1u) % 3u);
    put_dot_idx(p, dst, x1, y1, c1);
    put_dot_idx(p, dst, x2, y2, c2);
}

static void draw_landing_dust(const ReefPlayer *p, uint8_t *dst, int cx, int ay, unsigned age) {
    const uint8_t c1 = 16u, c2 = 1u;
    const int spread = 10 + (int)age * 2;
    const int lift = (int)(age < 4u ? age : 6u - age);
    put_dot_idx(p, dst, cx - spread, ay - lift, c1);
    put_dot_idx(p, dst, cx + spread, ay - lift, c1);
    put_dot_idx(p, dst, cx - spread - 4, ay + 1 - lift / 2, c2);
    put_dot_idx(p, dst, cx + spread + 4, ay + 1 - lift / 2, c2);
}

static void draw_grass_bubbles(const ReefPlayer *p, uint8_t *dst, unsigned tick) {
    const unsigned ph1 = tick % 18u, ph2 = (tick + 9u) % 18u;
    put_dot_idx(p, dst, 256 + (int)(ph1 % 3u) - 1, 238 - (int)ph1 * 3 / 2, 9u);
    put_dot_idx(p, dst, 268 - (int)(ph2 % 3u) + 1, 232 - (int)ph2 * 3 / 2, 16u);
}

static void draw_left_grass_bubbles(const ReefPlayer *p, uint8_t *dst, unsigned tick) {
    const unsigned ph1 = tick % 18u, ph2 = (tick + 10u) % 18u;
    put_dot_idx(p, dst, 46 + (int)(ph1 % 3u) - 1, 234 - (int)ph1 * 3 / 2, 9u);
    put_dot_idx(p, dst, 56 - (int)(ph2 % 3u) + 1, 228 - (int)ph2 * 3 / 2, 16u);
}

static void draw_cheer_bubbles(const ReefPlayer *p, uint8_t *dst, int cx, unsigned age) {
    if (age >= 24u) return;
    int lift = (int)age * 2;
    int spread = 18 + (int)(age / 3u);
    int sway = ((int)(age % 8u) - 4) / 2;
    put_dot_idx(p, dst, cx - spread + sway, 198 - lift, age < 16u ? 9u : 16u);
    if (age >= 4u && age < 22u)
        put_dot_idx(p, dst, cx + spread - sway, 204 - (int)((age - 4u) * 2u), age < 17u ? 9u : 16u);
}

static void draw_theme_ambience(const ReefPlayer *p, uint8_t *dst, unsigned back) {
    if (p->theme == 1u) {
        static const struct { int x0; int y0; unsigned per; unsigned ph; } motes[7] = {
            {52, 92, 110, 6}, {88, 66, 132, 34}, {148, 54, 120, 62},
            {210, 74, 132, 90}, {248, 108, 110, 18}, {118, 126, 150, 106}, {182, 116, 120, 44},
        };
        for (unsigned i = 0; i < 7u; i++) {
            unsigned ph = (back + motes[i].ph) % motes[i].per;
            if (ph > 56u) continue;
            int dy = (int)(ph / 4u);
            int dx = ((int)((ph + i * 7u) % 16u) - 8) / 3;
            put_dot_idx(p, dst, motes[i].x0 + dx, motes[i].y0 - dy, (ph >= 12u && ph <= 38u) ? 9u : 16u);
        }
        unsigned sph = back % 96u;
        if (sph >= 24u && sph <= 64u) {
            put_dot_idx(p, dst, 96, 245, (sph >= 36u && sph <= 52u) ? 8u : 16u);
            if (sph >= 38u && sph <= 50u) put_dot_idx(p, dst, 101, 246, 9u);
        }
    } else if (p->theme == 2u) {
        static const struct { int x0; int y0; unsigned per; unsigned ph; } glints[5] = {
            {66, 38, 110, 8}, {122, 32, 132, 42}, {174, 30, 120, 76},
            {226, 36, 132, 104}, {148, 86, 150, 26},
        };
        for (unsigned i = 0; i < 5u; i++) {
            unsigned ph = (back + glints[i].ph) % glints[i].per;
            if (ph > 50u) continue;
            int dx = (int)(ph / 3u) - 8;
            int dy = (int)(ph / 4u);
            uint8_t col = (ph >= 10u && ph <= 32u) ? 10u : (i & 1u ? 9u : 12u);
            put_dot_idx(p, dst, glints[i].x0 + dx, glints[i].y0 + dy, col);
        }
    }
}

static void draw_tap_ripple(const ReefPlayer *p, uint8_t *dst, unsigned age) {
    if (age >= 24u) return;
    const int cx = p->tap_x, cy = p->tap_y;
    const uint8_t hi = 9u, lo = 16u;
    const int r1 = 3 + (int)(age * 5u / 4u);
    const uint8_t col1 = age < 14u ? hi : lo;
    const int d1 = r1 * 7 / 10;
    put_dot_idx(p, dst, cx - r1, cy, col1);
    put_dot_idx(p, dst, cx + r1, cy, col1);
    put_dot_idx(p, dst, cx, cy - r1, col1);
    put_dot_idx(p, dst, cx, cy + r1, col1);
    if (age < 18u) {
        put_dot_idx(p, dst, cx - d1, cy - d1, lo);
        put_dot_idx(p, dst, cx + d1, cy - d1, lo);
        put_dot_idx(p, dst, cx - d1, cy + d1, lo);
        put_dot_idx(p, dst, cx + d1, cy + d1, lo);
    }
    if (age >= 5u && age < 20u) {
        const int r2 = 2 + (int)((age - 5u) * 4u / 5u);
        put_dot_idx(p, dst, cx - r2, cy, lo);
        put_dot_idx(p, dst, cx + r2, cy, lo);
    }
    const int lift = (int)age * 2;
    put_dot_idx(p, dst, cx - 5 + (int)(age % 3u) - 1, cy - 4 - lift, hi);
    if (age >= 3u && age < 21u)
        put_dot_idx(p, dst, cx + 6 - (int)(age % 3u), cy - 2 - (int)((age - 3u) * 7u / 4u), lo);
    if (age >= 6u && age < 22u)
        put_dot_idx(p, dst, cx + 1, cy - 6 - (int)((age - 6u) * 3u / 2u), hi);
    if (age >= 14u && age < 23u) {
        const int sr = 3 + (int)(age - 14u);
        put_dot_idx(p, dst, cx - sr, 23, age < 19u ? hi : lo);
        put_dot_idx(p, dst, cx + sr, 23, age < 19u ? hi : lo);
        if (age < 20u) put_dot_idx(p, dst, cx, 22, lo);
    }
}

static void draw_wake_bubble(const ReefPlayer *p, uint8_t *dst, int ax, int ay, int dir, unsigned age) {
    if (age < 2u || age >= 16u) return;
    int sway = ((int)(age % 6u) - 3) / 2;
    int bx = ax - dir * (6 + (int)age / 2) + sway;
    int by = ay - (int)(age * 2u);
    put_dot_idx(p, dst, bx, by, age < 11u ? 9u : 16u);
    if (age < 9u) put_dot_idx(p, dst, bx - dir * 3, by + 3, 16u);
}

static bool hero_faces_left_idx(const ReefPlayer *p, const uint8_t *dst, int hx, int step_dir) {
    if (step_dir) return step_dir < 0;
    int sum = 0, cnt = 0;
    int x0 = hx - 20; if (x0 < 0) x0 = 0;
    int x1 = hx + 20; if (x1 >= WIDTH) x1 = WIDTH - 1;
    for (int ly = 150; ly <= 196; ly += 2) {
        const uint8_t *row = dst + p->y[ly] * STRIDE;
        for (int lx = x0; lx <= x1; lx += 2) {
            uint8_t px = row[p->x[lx]];
            if (px == 15u || px == 10u) { /* slot 14 pupil_r or slot 9 eye_y */
                sum += lx - hx;
                cnt++;
            }
        }
    }
    return cnt > 0 && sum < 0;
}

static bool guest_faces_right_idx(const ReefPlayer *p, const uint8_t *dst, int gx, int gdir) {
    if (gdir) return gdir > 0;
    const int cx = 170 + gx;
    int sum = 0, cnt = 0;
    int x0 = cx - 18; if (x0 < 0) x0 = 0;
    int x1 = cx + 22; if (x1 >= WIDTH) x1 = WIDTH - 1;
    for (int ly = 120; ly <= 158; ly += 2) {
        const uint8_t *row = dst + p->y[ly] * STRIDE;
        for (int lx = x0; lx <= x1; lx += 2) {
            if (row[p->x[lx]] == 9u) { /* slot 8 eye_c */
                sum += lx - cx;
                cnt++;
            }
        }
    }
    if (cnt >= 2) return sum > cnt * 2;
    int ts = 0, tc = 0;
    int tx0 = cx - 18; if (tx0 < 0) tx0 = 0;
    int tx1 = cx + 20; if (tx1 >= WIDTH) tx1 = WIDTH - 1;
    for (int ly = 164; ly <= 198; ly++) {
        const uint8_t *row = dst + p->y[ly] * STRIDE;
        for (int lx = tx0; lx <= tx1; lx++) {
            if (row[p->x[lx]] == 14u) { /* slot 13 tie_r */
                ts += lx - cx;
                tc++;
            }
        }
    }
    return tc > 0 && ts > tc * 2;
}

static void draw_breath_bubble(const ReefPlayer *p, uint8_t *dst, int x0, int y0, unsigned tick,
                               unsigned phase_offset) {
    const unsigned age = (tick + phase_offset) % 216u;
    if (age >= 44u) return;
    int sway = (int)((age + phase_offset) % 16u) - 8;
    sway = ((sway < 0 ? -sway : sway) - 4) / 2;
    int bx = x0 + sway;
    int by = y0 - (int)(age * 34u / 44u);
    if (age >= 42u) {
        put_dot_idx(p, dst, bx - 1, by, 9u);
        put_dot_idx(p, dst, bx + 1, by, 9u);
        return;
    }
    put_dot_idx(p, dst, bx, by, 9u);
    if (age < 36u) put_dot_idx(p, dst, bx + 1, by + 1, 16u);
}

static void draw_food_pellets(const ReefPlayer *p, uint8_t *dst, unsigned tick, bool duo, const ReefFeed *f) {
    static const struct { int x0; int drift; unsigned start; unsigned dur; } solo_p[3] = {
        {134,  6,  6, 88},
        {158, -8, 18, 92},
        {146, -2, 32, 94},
    };
    static const struct { int x0; int drift; unsigned start; unsigned dur; } duo_p[3] = {
        {128,  6,  6, 84},
        {150, -6, 16, 88},
        {168, -8, 28, 78},
    };
    const uint8_t core = 12u, glint = 10u, ripple = 9u;
    for (unsigned i = 0; i < 3u; i++) {
        int x0 = duo ? duo_p[i].x0 : solo_p[i].x0;
        const int drift = duo ? duo_p[i].drift : solo_p[i].drift;
        const unsigned start = duo ? duo_p[i].start : solo_p[i].start;
        const unsigned dur = duo ? duo_p[i].dur : solo_p[i].dur;
        if (tick < start) continue;
        const bool to_guest = duo && i == 2u && (!f || f->whole);
        const int target_y = to_guest ? 176 : 194;
        if (to_guest) {
            int g_anchor = f ? (170 + f->guest_x) : 205;
            x0 = g_anchor - drift;
        } else if (f) {
            static const int spread[3] = {-8, 8, 1};
            x0 = f->landing[i] + 9 + spread[i] - drift;
        }
        unsigned age = tick - start;
        if (age < 18u) {
            int rx = 3 + (int)(age * 2u / 3u), cy = 23;
            for (int dx = -rx; dx <= rx; dx += 2) {
                int dy = (dx * dx < rx * rx / 2) ? 1 : 0;
                put_dot_idx(p, dst, x0 + dx, cy - dy, ripple);
                put_dot_idx(p, dst, x0 + dx, cy + dy, ripple);
            }
            if (age < 10u) {
                int spx = 2 + (int)age / 2;
                int spy = (int)(age < 5u ? age : 9u - age);
                put_dot_idx(p, dst, x0 - spx, 21 - spy, glint);
                put_dot_idx(p, dst, x0 + spx, 21 - spy, ripple);
            }
        }
        if (age >= dur) {
            unsigned pop = age - dur;
            if (pop < 10u) {
                int cx = x0 + drift, cy = target_y, r = 2 + (int)pop / 2;
                put_dot_idx(p, dst, cx - r, cy - r / 2, glint);
                put_dot_idx(p, dst, cx + r, cy - r / 2, glint);
                put_dot_idx(p, dst, cx - r / 2, cy + r / 2, ripple);
                put_dot_idx(p, dst, cx + r / 2, cy + r / 2, ripple);
            }
            if (pop >= 4u && pop < 14u) {
                int fall = (int)(pop - 4u);
                int cx = x0 + drift;
                put_dot_idx(p, dst, cx - 3 - fall / 3, target_y + 2 + fall, core);
                if (pop < 11u) put_dot_idx(p, dst, cx + 3 + fall / 4, target_y + 1 + fall * 4 / 5, glint);
            }
            continue;
        }
        unsigned u = age * 256u / dur;
        unsigned ease = u * (512u - u) / 256u;
        int sway = ((int)((age + i * 5u) % 16u) - 8);
        sway = (sway < 0 ? -sway : sway) - 4;
        int px = x0 + (drift * (int)u) / 256 + sway / 2;
        int py = 24 + (int)((target_y - 24) * ease / 256u);
        put_dot_idx(p, dst, px, py, glint);
        put_dot_idx(p, dst, px + 1, py, core);
        put_dot_idx(p, dst, px, py + 1, core);
        put_dot_idx(p, dst, px + 1, py + 1, core);
        if (age > 4u && (age & 1u)) put_dot_idx(p, dst, px - sway / 3, py - 4, ripple);
    }
}

static inline bool thought_same_cloud(uint8_t cur, uint8_t other) {
    uint8_t gc = rw_thought_cloud_group(cur);
    uint8_t go = rw_thought_cloud_group(other);
    if (!gc) return other == cur;
    if (gc == go) return true;
    /* Seamless handoff when Plankton's cloud expands into joint BOTH_BUBBLE / BOTH_JELLY */
    if ((gc == 1u && go == 3u) || (gc == 3u && go == 1u)) return true;
    return false;
}

/* Stateless O(1) lifecycle tracker for spring pop-in, in-cloud icon morph, and sparkle pop-out */
static void thought_span(const ReefPlayer *p, unsigned track, unsigned tick, uint8_t th,
                         unsigned *out_cloud_age, unsigned *out_cloud_rem, unsigned *out_icon_age) {
    const unsigned len = reef_length(p, track);
    const unsigned back_lim = tick > 20u ? tick - 20u : 0u;
    const unsigned fwd_lim  = tick + 12u < len ? tick + 12u : len;

    Aqd5CmdView v;
    if (!command_view(p, track, tick, &v)) {
        *out_cloud_age = 16u;
        *out_icon_age  = 16u;
        *out_cloud_rem = 12u;
        return;
    }
    unsigned cur_at = u16(v.cmd);
    unsigned icon_start = cur_at, cloud_start = cur_at;
    bool icon_open = true;
    while (cloud_start > back_lim) {
        Aqd5CmdView vp;
        if (!command_view(p, track, cloud_start - 1u, &vp)) break;
        uint8_t pth = (uint8_t)(u16(vp.cmd + 4) >> 11);
        if (!thought_same_cloud(th, pth)) break;
        unsigned prev_at = u16(vp.cmd);
        if (icon_open && pth == th) icon_start = prev_at;
        else icon_open = false;
        cloud_start = prev_at;
        if (prev_at == 0u) break;
    }
    unsigned cloud_end = v.next_at;
    while (cloud_end < fwd_lim) {
        Aqd5CmdView vn;
        if (!command_view(p, track, cloud_end, &vn)) break;
        uint8_t nth = (uint8_t)(u16(vn.cmd + 4) >> 11);
        if (!thought_same_cloud(th, nth)) break;
        if (vn.next_at <= cloud_end) break;
        cloud_end = vn.next_at;
    }
    if (cloud_start < back_lim) cloud_start = back_lim;
    if (icon_start < back_lim) icon_start = back_lim;
    *out_cloud_age = tick - cloud_start;
    *out_icon_age  = tick - icon_start;
    *out_cloud_rem = (cloud_end > tick) ? (cloud_end - tick) : 1u;
}

static bool scene_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens, unsigned track, unsigned tick,
                      const ReefFeed *f, unsigned age, unsigned tap_age) {
    if (!p || !idx480 || !p->data ||
        (lens != 50u && lens != 60u && lens != 70u && lens != 80u) ||
        tick >= reef_length(p, track))
        return false;
    if (lens != p->lens) {
        p->lens = lens;
        p->width  = lens == 50u ? 300u : lens == 60u ? 366u : lens == 70u ? 432u : 480u;
        p->height = lens == 50u ? 308u : lens == 60u ? 376u : lens == 70u ? 444u : 480u;
        for (unsigned i = 0; i <= WIDTH; i++) p->x[i] = (uint16_t)((i * p->width + WIDTH / 2u) / WIDTH);
        for (unsigned i = 0; i <= HEIGHT; i++) p->y[i] = (uint16_t)((i * p->height + HEIGHT / 2u) / HEIGHT);
        memset(idx480, 0, STRIDE * STRIDE);
    }
    uint8_t *dst = idx480 + (STRIDE - p->height) / 2u * STRIDE + (STRIDE - p->width) / 2u;
    if (p->width == STRIDE && p->height == STRIDE) {
        memset(idx480, 0, STRIDE * STRIDE);
    } else {
        for (unsigned y = 0; y < p->height; y++) memset(dst + y * STRIDE, 0, p->width);
    }

    ReefPose q;
    if (!reef_pose(p, track, tick, f, age, &q)) return false;
    Aqd5CmdView cur;
    if (!command_view(p, track, tick, &cur)) return false;
    const unsigned nb = p->backgrounds, back = q.back, h = q.hero, g = q.guest;
    const int hx = q.x, step_dir = q.dir;
    const unsigned sprite_base = 2u + 2u * nb;

    int h_jolt = 0, g_jolt = 0;
    if (!f && tap_age >= 2u && tap_age <= 7u) {
        int dir_h = hx >= (int)p->tap_x ? 1 : -1;
        if (hx + dir_h >= 64 && hx + dir_h <= 220) h_jolt = dir_h;
        if (g) {
            int gx_abs = 170 + q.gx;
            int dir_g = gx_abs >= (int)p->tap_x ? 1 : -1;
            if (q.gx + dir_g >= 24 && q.gx + dir_g <= 92) g_jolt = dir_g;
        }
    }

    Aqd6Bubble bubs[AQD6_MAX_FRAME_BUB];
    unsigned n_bubs = 0;
    int bank = -1;

    if (p->is_aqd6) {
        bank = aqd6_find_bank(&p->aqd5, lens);
        if (bank < 0) return false;
        const uint8_t *sptr = NULL;
        size_t slen = 0;
        if (!aqd6_get_static(&p->aqd5, (unsigned)bank, false, &sptr, &slen) ||
            !paint_native_full_idx(dst, p->width, p->height, sptr, slen))
            return false;
        if (!aqd6_get_bubbles(&p->aqd5, back, bubs, AQD6_MAX_FRAME_BUB, &n_bubs))
            return false;
        reef_world_draw_bg(dst, p->width, p->height, STRIDE, back, p->aqd5.bg_seed, bubs, n_bubs);
    } else {
        if (!paint_scaled_idx(p, dst, 0u, 0) ||
            !paint_scaled_idx(p, dst, 2u + back, 0))
            return false;
    }

    draw_theme_ambience(p, dst, back);

    if (p->is_aqd6) {
        if ((g && !paint_native_sprite_idx(p, dst, (unsigned)bank, g - 1u, 20 + q.gx + g_jolt, false, 0u)) ||
            !paint_native_sprite_idx(p, dst, (unsigned)bank, h - 1u, hx + h_jolt - 150, false, 0u))
            return false;
    } else {
        if ((g && !paint_scaled_idx(p, dst, sprite_base + g - 1u, 20 + q.gx + g_jolt)) ||
            !paint_scaled_idx(p, dst, sprite_base + h - 1u, hx + h_jolt - 150))
            return false;
    }

    if (!f && tap_age >= 3u && tap_age <= 17u) {
        const uint8_t glint = 10u, hi = 9u;
        const int lift = (int)((tap_age - 3u) / 3u);
        const uint8_t col = tap_age < 12u ? glint : hi;
        put_dot_idx(p, dst, hx + h_jolt - 3, 146 - lift, col);
        put_dot_idx(p, dst, hx + h_jolt + 3, 143 - lift, hi);
        if (g && 170 + q.gx >= 40 && 170 + q.gx <= 265) {
            put_dot_idx(p, dst, 170 + q.gx + g_jolt - 4, 114 - lift, col);
            put_dot_idx(p, dst, 170 + q.gx + g_jolt + 4, 111 - lift, hi);
        }
    }

    int gdir = 0;
    if (g && (!f || !f->whole) && cur.has_prev && (u16(cur.prev + 4) & LAYER_MASK) && (int)cur.prev[7] != q.gx) {
        unsigned g_age = tick - u16(cur.cmd);
        int gd = q.gx > (int)cur.prev[7] ? 1 : -1;
        if (g_age <= 2u) {
            gdir = gd;
            draw_foot_dust(p, dst, 172 + q.gx - gdir * 10, 222, gdir, tick + 3u);
            if (q.gx >= 52 && q.gx <= 118) draw_grass_bubbles(p, dst, tick);
        } else if (g_age < 16u) {
            draw_wake_bubble(p, dst, 172 + q.gx, 218, gd, g_age);
        }
    }

    const bool show_hb = (tick % 216u) < 44u;
    const bool show_gb = g && ((tick + 108u) % 216u) < 44u;
    const int hero_b_x = show_hb ? (hero_faces_left_idx(p, dst, hx, step_dir) ? hx - 18 : hx + 18) : 0;
    const int guest_b_x = show_gb ? (guest_faces_right_idx(p, dst, q.gx, gdir) ? 216 + q.gx : 128 + q.gx) : 0;

    if (g && (f || track == p->feed_duo_track)) {
        if (!f || (f->whole && f->track == p->feed_duo_track)) {
            const unsigned dt = f ? age : tick;
            if (dt >= 36u && dt < 60u)
                draw_cheer_bubbles(p, dst, 172 + q.gx, dt - 36u);
            if (dt >= 79u && dt <= 84u)
                draw_landing_dust(p, dst, 172 + q.gx, 222, dt - 79u);
        } else if (f->cheer != NO_CUE) {
            if (age >= (unsigned)f->cheer + 4u && age < (unsigned)f->cheer + 28u)
                draw_cheer_bubbles(p, dst, 172 + q.gx, age - ((unsigned)f->cheer + 4u));
            if (age >= (unsigned)f->cheer + 47u && age <= (unsigned)f->cheer + 52u)
                draw_landing_dust(p, dst, 172 + q.gx, 222, age - ((unsigned)f->cheer + 47u));
        }
    }

    if (step_dir) {
        draw_foot_dust(p, dst, hx, 240, step_dir, tick);
        if (hx <= 86) draw_left_grass_bubbles(p, dst, tick);
    } else if ((!f || !f->whole) && cur.has_prev && (int)cur.prev[6] != hx) {
        unsigned h_age = tick - u16(cur.cmd);
        if (h_age >= 2u && h_age < 16u) {
            int hd = hx > (int)cur.prev[6] ? 1 : -1;
            draw_wake_bubble(p, dst, hx, 232, hd, h_age);
        }
    }

    if (show_hb) draw_breath_bubble(p, dst, hero_b_x, 168, tick, 0u);
    if (show_gb && guest_b_x >= 10 && guest_b_x < 288)
        draw_breath_bubble(p, dst, guest_b_x, 148, tick, 108u);

    if (p->is_aqd6) {
        const uint8_t *sptr = NULL;
        size_t slen = 0;
        if (!aqd6_get_static(&p->aqd5, (unsigned)bank, true, &sptr, &slen) ||
            !paint_native_full_idx(dst, p->width, p->height, sptr, slen))
            return false;
        reef_world_draw_fg(dst, p->width, p->height, STRIDE, back, p->aqd5.bg_seed, bubs, n_bubs);
    } else {
        if (!paint_scaled_idx(p, dst, 1u, 0) || !paint_scaled_idx(p, dst, 2u + nb + back, 0))
            return false;
    }

    if (f || track >= p->loop_tracks)
        draw_food_pellets(p, dst, f ? age : tick, (f ? f->track : track) == p->feed_duo_track, f);

    if (!p->hide_thoughts) {
        uint8_t th = q.thought;
        unsigned cloud_age = 16u, cloud_rem = 12u, icon_age = 16u;
        bool live_override = false;
        /* Live reactive overrides: tap-glass surprise & feeding excitement */
        if (!f && tap_age >= 3u && tap_age <= 19u) {
            th = (g && 170 + q.gx >= 40 && 170 + q.gx <= 265) ? RW_TH_BOTH_EXCLAIM : RW_TH_PK_EXCLAIM;
            cloud_age = icon_age = tap_age - 3u;
            cloud_rem = 20u - tap_age;
            live_override = true;
        } else if (f) {
            const bool is_duo_feed = (f->track == p->feed_duo_track) && (g != 0u);
            if (age >= 4u && age < 38u) {
                th = is_duo_feed ? RW_TH_BOTH_FEED : RW_TH_PK_FEED;
                cloud_age = icon_age = age - 4u;
                cloud_rem = 38u - age;
                live_override = true;
            } else if (age >= 92u && age < 134u) {
                th = is_duo_feed ? RW_TH_BOTH_HEART : RW_TH_PK_NOTE;
                cloud_age = icon_age = age - 92u;
                cloud_rem = 134u - age;
                live_override = true;
            }
        }
        if (th) {
            if (!live_override) {
                const bool use_feed_track = (f && f->whole && age > 0u && age + 1u < reef_length(p, f->track));
                thought_span(p, use_feed_track ? f->track : track, use_feed_track ? age : tick,
                             th, &cloud_age, &cloud_rem, &icon_age);
            }
            reef_world_draw_thought(dst, p->width, p->height, STRIDE, th,
                                    hx + h_jolt, g != 0u, q.gx + g_jolt, tick,
                                    cloud_age, cloud_rem, icon_age);
        }
    }
    return true;
}

static void caption_idx(uint8_t *dst, unsigned width, const char *s) {
    static const char glyphs[] = "0123456789.:LANP ";
    static const uint16_t bits[] = {
        075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
        000002, 002020, 044447, 025755, 057775, 075744, 0
    };
    size_t count = strlen(s);
    if (!count || count > 25u) return;
    unsigned k = width == WIDTH ? 2u : 3u, left = (width - (4u * (unsigned)count - 1u) * k) / 2u;
    for (unsigned n = 0; n < count; n++) {
        const char *glyph = strchr(glyphs, s[n]);
        if (!glyph) continue;
        uint16_t mask = bits[glyph - glyphs];
        for (unsigned y = 0; y < 5u * k; y++) {
            for (unsigned x = 0; x < 3u * k; x++) {
                if ((mask >> (14u - 3u * (y / k) - x / k)) & 1u)
                    dst[(34u + y) * STRIDE + left + 4u * k * n + x] = 9u; /* slot 8 bright cyan */
            }
        }
    }
}

static void draw_pet_pellets_idx(const ReefPlayer *p, uint8_t *dst) {
    const ReefPet *pt = &p->pet;
    if (!pt->feed_active) return;
    const uint8_t core = 12u, glint = 10u, ripple = 9u;
    for (int i = 0; i < 3; i++) {
        const PetPellet *pl = &pt->pellets[i];
        if (pt->feed_age >= pl->spawn_tick && pt->feed_age < pl->spawn_tick + 18u) {
            unsigned age = pt->feed_age - pl->spawn_tick;
            int x0 = rw_roundi(pl->x);
            int rx = 3 + (int)(age * 2u / 3u), cy = 23;
            for (int dx = -rx; dx <= rx; dx += 2) {
                int dy = (dx * dx < rx * rx / 2) ? 1 : 0;
                put_dot_idx(p, dst, x0 + dx, cy - dy, ripple);
                put_dot_idx(p, dst, x0 + dx, cy + dy, ripple);
            }
        }
        if (pl->active && !pl->caught) {
            int px = rw_roundi(pl->x), py = rw_roundi(pl->y);
            put_dot_idx(p, dst, px, py, glint);
            put_dot_idx(p, dst, px + 1, py, core);
            put_dot_idx(p, dst, px, py + 1, core);
            put_dot_idx(p, dst, px + 1, py + 1, core);
            if (pt->feed_age & 1u) put_dot_idx(p, dst, px, py - 4, ripple);
        } else if (pl->pop_age > 0u && pl->pop_age < 15u) {
            int cx = rw_roundi(pl->x), cy = rw_roundi(pl->y);
            int r = 2 + (int)(pl->pop_age / 2u);
            put_dot_idx(p, dst, cx - r, cy - r / 2, glint);
            put_dot_idx(p, dst, cx + r, cy - r / 2, glint);
            put_dot_idx(p, dst, cx - r / 2, cy + r / 2, ripple);
            put_dot_idx(p, dst, cx + r / 2, cy + r / 2, ripple);
        }
    }
}

static bool scene_pet_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens) {
    if (!p || !idx480 || !p->data || !p->is_aqd6 ||
        (lens != 50u && lens != 60u && lens != 70u && lens != 80u))
        return false;
    if (lens != p->lens) {
        p->lens = lens;
        p->width  = lens == 50u ? 300u : lens == 60u ? 366u : lens == 70u ? 432u : 480u;
        p->height = lens == 50u ? 308u : lens == 60u ? 376u : lens == 70u ? 444u : 480u;
        for (unsigned i = 0; i <= WIDTH; i++) p->x[i] = (uint16_t)((i * p->width + WIDTH / 2u) / WIDTH);
        for (unsigned i = 0; i <= HEIGHT; i++) p->y[i] = (uint16_t)((i * p->height + HEIGHT / 2u) / HEIGHT);
        memset(idx480, 0, STRIDE * STRIDE);
    }
    uint8_t *dst = idx480 + (STRIDE - p->height) / 2u * STRIDE + (STRIDE - p->width) / 2u;
    if (p->width == STRIDE && p->height == STRIDE) {
        memset(idx480, 0, STRIDE * STRIDE);
    } else {
        for (unsigned y = 0; y < p->height; y++) memset(dst + y * STRIDE, 0, p->width);
    }

    const int bank = aqd6_find_bank(&p->aqd5, lens);
    if (bank < 0) return false;

    const ReefPet *pt = &p->pet;
    const unsigned back = pt->step_count % p->backgrounds;

    const uint8_t *sptr = NULL;
    size_t slen = 0;
    Aqd6Bubble bubs[AQD6_MAX_FRAME_BUB];
    unsigned n_bubs = 0;
    if (!aqd6_get_static(&p->aqd5, (unsigned)bank, false, &sptr, &slen) ||
        !paint_native_full_idx(dst, p->width, p->height, sptr, slen) ||
        !aqd6_get_bubbles(&p->aqd5, back, bubs, AQD6_MAX_FRAME_BUB, &n_bubs))
        return false;

    reef_world_draw_bg_ex(dst, p->width, p->height, STRIDE, back, p->aqd5.bg_seed, bubs, n_bubs, &pt->wfx);
    draw_theme_ambience(p, dst, back);

    /* Render 100% crisp, untouched 1:1 native AQD6 hand-drawn sprites (zero procedural cuts!) */
    const bool sb_visible = (pt->sb_presence != SB_AWAY);
    const bool pk_visible = !(p->trans_mode == REEF_TRANS_BOOT && p->trans_frame < 13u);
    const int sb_dx = rw_roundi(pt->sb.x) - 150;
    const int pk_dx = rw_roundi(pt->pk.x) - 150;
    /* 1.4.7 / 1.4.8 Draw Bikini Bottom Bubble Wand OR Bamboo Jellyfish Net BEFORE SpongeBob cel
     * -> 100% true hand/finger occlusion & ZERO character sprite pixel modification! */
    if (sb_visible && p->trans_mode == REEF_TRANS_NONE && pt->sb.x <= 262.0f) {
        unsigned bph = (pt->sb.clip_tick > 0u) ? (unsigned)(pt->sb.clip_tick - 1u) : 0u;
        if (pt->sb.clip == SCLIP_BLOW) {
            reef_world_draw_sb_wand(dst, p->width, p->height, STRIDE,
                                    (float)rw_roundi(pt->sb.x), pt->sb.face,
                                    pt->sb.sprite_id, bph, pt->sb.blow_style);
        } else if (pt->sb.clip == SCLIP_JELLY) {
            reef_world_draw_sb_jelly_net(dst, p->width, p->height, STRIDE,
                                         (float)rw_roundi(pt->sb.x), pt->sb.face,
                                         pt->sb.sprite_id, bph);
        }
    }
    if (sb_visible && !paint_native_sprite_idx(p, dst, (unsigned)bank, pt->sb.sprite_id - 1u,
                                               sb_dx, pt->sb.sprite_flip, 0u))
        return false;
    if (pk_visible && !paint_native_sprite_idx(p, dst, (unsigned)bank, pt->pk.sprite_id - 1u,
                                               pk_dx, pt->pk.sprite_flip, 0u))
        return false;

    /* Grounded micro-physics: foot dust on steps, grass ripples, cheer bubbles & landing dust */
    if (pk_visible && pt->pk.vx != 0.0f) {
        int dir = pt->pk.vx > 0.0f ? 1 : -1;
        draw_foot_dust(p, dst, rw_roundi(pt->pk.x), 240, dir, pt->step_count);
        if (pt->pk.x >= 16.0f && pt->pk.x <= 84.0f) draw_left_grass_bubbles(p, dst, pt->step_count);
    }
    if (sb_visible && pt->sb.vx != 0.0f) {
        int dir = pt->sb.vx > 0.0f ? 1 : -1;
        draw_foot_dust(p, dst, rw_roundi(pt->sb.x) - dir * 10, 224, dir, pt->step_count + 3u);
        if (pt->sb.x >= 222.0f && pt->sb.x <= 296.0f) draw_grass_bubbles(p, dst, pt->step_count);
    }
    if (sb_visible && pt->sb.clip == SCLIP_CHEER) {
        if (pt->sb.clip_tick >= 4u && pt->sb.clip_tick < 28u)
            draw_cheer_bubbles(p, dst, rw_roundi(pt->sb.x), pt->sb.clip_tick - 4u);
        if (pt->sb.clip_tick >= 46u && pt->sb.clip_tick <= 51u)
            draw_landing_dust(p, dst, rw_roundi(pt->sb.x), 224, pt->sb.clip_tick - 46u);
    } else if (sb_visible && pt->sb.clip == SCLIP_JELLY) {
        if (pt->sb.clip_tick >= 10u && pt->sb.clip_tick < 26u)
            draw_cheer_bubbles(p, dst, rw_roundi(pt->sb.x), pt->sb.clip_tick - 10u);
        if (pt->sb.clip_tick >= 25u && pt->sb.clip_tick <= 30u)
            draw_landing_dust(p, dst, rw_roundi(pt->sb.x), 224, pt->sb.clip_tick - 25u);
    }
    /* Soft underwater breath bubbles (suppressed during boot/shutdown or snot-bubble sleep!) */
    const bool show_hb = (p->trans_mode == REEF_TRANS_NONE) && (pt->pk.nap_stage != 2u) && ((pt->step_count % 216u) < 44u);
    const bool show_gb = (p->trans_mode == REEF_TRANS_NONE) && (pt->sb.nap_stage != 2u) && sb_visible && pt->sb.x <= 278.0f && ((pt->step_count + 108u) % 216u) < 44u;
    if (show_hb)
        draw_breath_bubble(p, dst, rw_roundi(pt->pk.x) + pt->pk.face * 16, 168, pt->step_count, 0u);
    if (show_gb)
        draw_breath_bubble(p, dst, rw_roundi(pt->sb.x) + pt->sb.face * 32, 148, pt->step_count, 108u);

    /* Foreground seagrass & glass-bead bubbles (true 3D occlusion + physical contact sway & spores!) */
    if (!aqd6_get_static(&p->aqd5, (unsigned)bank, true, &sptr, &slen) ||
        !paint_native_full_idx(dst, p->width, p->height, sptr, slen))
        return false;
    reef_world_draw_fg_ex(dst, p->width, p->height, STRIDE, back, p->aqd5.bg_seed, bubs, n_bubs, &pt->wfx);

    /* Real physics feeding pellets, blown soap bubbles, Secret Formula hologram & sleep snot-bubbles! */
    if (p->trans_mode == REEF_TRANS_NONE) {
        const bool pk_scheming = (pt->pk.clip == PCLIP_SCHEME && pt->pk.state != PET_TURN);
        if (pk_scheming || pt->holo_burst_age > 0u) {
            unsigned h_ct = (pt->pk.clip_tick > 0u) ? (unsigned)(pt->pk.clip_tick - 1u) : 0u;
            reef_world_draw_pk_holo(dst, p->width, p->height, STRIDE,
                                    (float)rw_roundi(pt->pk.x), pt->pk.face,
                                    pk_scheming, h_ct,
                                    pt->holo_burst_age, pt->holo_x, pt->holo_y,
                                    pt->step_count);
        }
        if (pk_visible && (pt->pk.nap_stage == 2u || pt->pk.sleep_pop_age > 0u)) {
            reef_world_draw_sleep_fx(dst, p->width, p->height, STRIDE,
                                     (float)rw_roundi(pt->pk.x), pt->pk.face, true,
                                     pt->pk.nap_stage, pt->pk.nap_age, pt->pk.sleep_pop_age,
                                     pt->step_count);
        }
        if (sb_visible && pt->sb.x <= 268.0f && (pt->sb.nap_stage == 2u || pt->sb.sleep_pop_age > 0u)) {
            reef_world_draw_sleep_fx(dst, p->width, p->height, STRIDE,
                                     (float)rw_roundi(pt->sb.x), pt->sb.face, false,
                                     pt->sb.nap_stage, pt->sb.nap_age, pt->sb.sleep_pop_age,
                                     pt->step_count);
        }
        for (int i = 0; i < 6; i++) {
            if (pt->soap[i].active) {
                reef_world_draw_soap_bubble_ex(dst, p->width, p->height, STRIDE,
                                               pt->soap[i].x, pt->soap[i].y, pt->soap[i].r,
                                               pt->soap[i].pop_age, pt->soap[i].kind, pt->soap[i].age);
            }
        }
    }
    draw_pet_pellets_idx(p, dst);
    if (pt->tap_active && pt->tap_age < 24u) {
        p->tap_x = pt->tap_x;
        p->tap_y = pt->tap_y;
        draw_tap_ripple(p, dst, pt->tap_age);
    }

    /* Expressive 7-puff thought clouds & grounded comic emotes */
    if (!p->hide_thoughts && pt->th_code != 0u && p->trans_mode != REEF_TRANS_SHUTDOWN) {
        unsigned rem_eff = pt->th_next ? 12u : pt->th_rem;
        reef_world_draw_thought_ex(dst, p->width, p->height, STRIDE, pt->th_code,
                                   pt->pk.x, 0.0f, sb_visible, pt->sb.x, 0.0f,
                                   pt->step_count, pt->th_age, rem_eff, pt->th_icon_age);
    }

    /* 1.4.3 Symmetric Giant Ocean Wave Boot (L->R), SW1 Hold Wave Cue & Shutdown (R->L) */
    if (p->trans_mode == REEF_TRANS_BOOT) {
        reef_world_draw_boot_fx(dst, p->width, p->height, STRIDE, p->trans_frame, pt->pk.x);
    } else if (p->trans_mode == REEF_TRANS_SHUTDOWN) {
        reef_world_draw_shutdown_fx(dst, p->width, p->height, STRIDE, p->trans_frame, p->moon_pre_risen);
    } else if (p->hold_cue) {
        reef_world_draw_hold_wave_cue(dst, p->width, p->height, STRIDE, p->hold_cue_tick);
    }
    return true;
}

bool reef_show_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens, unsigned track, unsigned tick) {
    return scene_idx(p, idx480, lens, track, tick, NULL, 0u, 24u);
}

bool reef_draw_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens, uint32_t index, const char *address) {
    if (!p || !idx480 || !p->cycle || (!address && index >= p->cycle)) return false;
    unsigned cursor = address ? p->cursor : index;
    unsigned tick = cursor;
    unsigned track = locate(p, &tick);

    /* 1.2.0 Live Aquatic Pet Engine (real-time autonomous AI + soft-body water physics!) */
    if (p->pet_mode && p->is_aqd6) {
        if (!address) {
            if (p->feed_pending) {
                p->feed_pending = false;
                pet_on_feed(&p->pet);
            }
            unsigned steps = 0u;
            if (p->pet.step_count == 0u && index == 0u) {
                steps = 1u;
            } else if (index == p->pet.last_index) {
                steps = 0u;
            } else {
                unsigned delta = (index + p->cycle - p->pet.last_index) % p->cycle;
                if (delta <= 600u) {
                    steps = delta;
                } else {
                    /* Deterministic fast-warmup when scrubbing randomly in WASM review UI */
                    pet_init(&p->pet, 0x20261228u ^ ((index / 360u) * 0x9e3779b1u));
                    steps = 48u + (index % 360u);
                }
            }
            Aqd6Bubble bubs[AQD6_MAX_FRAME_BUB];
            unsigned n_bubs = 0;
            if (p->trans_mode == REEF_TRANS_SHUTDOWN) {
                /* Cozy hand-drawn drowsy eyelid farewell right before giant ocean wave sweeps R->L! */
                PetActor *pk = &p->pet.pk;
                pk->vx = 0.0f;
                if (pk->clip == PCLIP_NONE && pk->state != PET_TURN) {
                    const bool r = (pk->face > 0);
                    pk->sprite_flip = false;
                    pk->sprite_id = (p->trans_frame <= 3u) ? (r ? 92u : 14u)
                                  : (p->trans_frame <= 7u) ? (r ? 94u : 16u)
                                                           : (r ? 96u : 18u);
                }
                if (p->pet.sb_presence == SB_HERE) {
                    PetActor *sb = &p->pet.sb;
                    sb->vx = 0.0f;
                    if (sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                        const bool r = (sb->face > 0);
                        sb->sprite_flip = false;
                        sb->sprite_id = (p->trans_frame <= 5u)
                            ? (r ? CLIP_SB_HALF_R  : CLIP_SB_HALF_L)
                            : (r ? CLIP_SB_BLINK_R : CLIP_SB_BLINK_L);
                    }
                }
            } else if (p->trans_mode == REEF_TRANS_BOOT) {
                /* Direct Giant Wave Boot staging: wave sweeps L->R immediately -> Plankton strides in & sparkles! */
                p->pet.step_count++;
                pet_step_thought(&p->pet);
                unsigned f = p->trans_frame;
                PetActor *pk = &p->pet.pk;
                pk->face = 1;
                pk->want_face = 1;
                float dest = (p->pet.sb_presence == SB_HERE)
                             ? rw_clampf(p->pet.sb.x - 106.0f, 64.0f, 128.0f)
                             : 128.0f;
                if (f < 13u) {
                    pk->x = -26.0f;
                    pk->vx = 0.0f;
                    pk->sprite_id = CLIP_PK_HOME_R;
                    pk->sprite_flip = false;
                    pk->face_rig_ok = false;
                } else if (f <= 34u) {
                    /* Energetic grounded stride-in right behind the sweeping ocean wave! */
                    float u = (float)(f - 13u) * (1.0f / 21.0f);
                    float e = 1.0f - (1.0f - u) * (1.0f - u);
                    float nx = -26.0f + (dest + 26.0f) * e;
                    pk->vx = nx - pk->x;
                    pk->x = nx;
                    pk->sprite_id = CLIP_PK_WALK_R[pk->walk_tick % 28u];
                    pk->sprite_flip = false;
                    pk->walk_tick++;
                    pk->face_rig_ok = true;
                } else {
                    /* Arrived center-stage: upward sparkle glance + crisp hand-drawn double-blink + musical note! */
                    pk->x = dest;
                    pk->vx = 0.0f;
                    pk->walk_tick = 0u;
                    pk->sprite_flip = false;
                    pk->face_rig_ok = true;
                    if (f == 38u) {
                        pet_emit_thought(&p->pet, RW_TH_PK_NOTE, 14u, 0u, 0u, true);
                    }
                    if (f == 36u || f == 37u)      pk->sprite_id = 90u;
                    else if (f == 40u || f == 45u) pk->sprite_id = 94u;
                    else if (f == 41u || f == 46u) pk->sprite_id = 96u;
                    else if (f == 42u)             pk->sprite_id = 98u;
                    else if (f == 47u)             pk->sprite_id = 99u;
                    else                           pk->sprite_id = CLIP_PK_HOME_R;
                }
            } else {
                for (unsigned s = 0; s < steps; s++) {
                    unsigned bk = p->pet.step_count % p->backgrounds;
                    if (!aqd6_get_bubbles(&p->aqd5, bk, bubs, AQD6_MAX_FRAME_BUB, &n_bubs))
                        n_bubs = 0;
                    pet_step(&p->pet, p->aqd5.bg_seed, bk, bubs, n_bubs);
                }
                if (p->hold_cue) {
                    p->hold_cue_tick++;
                    /* Glance curiously toward the gathering wave crest on the right edge! */
                    p->pet.pk.attn_mode = ATTN_WORLD;
                    p->pet.pk.attn_x = 285.0f;
                    p->pet.pk.attn_y = 148.0f;
                    p->pet.pk.tgt_ant_l = 0.65f;
                    p->pet.pk.tgt_ant_r = 0.72f;
                }
            }
            p->pet.last_index = index;
            p->cursor = cursor;
            p->action = track;
            p->delay = tick;
        }
        if (!scene_pet_idx(p, idx480, lens)) return false;
        if (!address) {
            if (p->trans_mode == REEF_TRANS_BOOT) {
                if (++p->trans_frame >= REEF_BOOT_FRAMES) {
                    p->trans_mode = REEF_TRANS_NONE;
                    p->trans_frame = 0u;
                }
            } else if (p->trans_mode == REEF_TRANS_SHUTDOWN) {
                if (p->trans_frame + 1u < REEF_SHUTDOWN_FRAMES) {
                    p->trans_frame++;
                } else {
                    p->shutdown_done = true;
                }
            }
        }
        uint8_t *dst = idx480 + (STRIDE - p->height) / 2u * STRIDE + (STRIDE - p->width) / 2u;
        if (address) caption_idx(dst, p->width, address);
        return true;
    }

    if (!address && p->feed_pending) {
        p->feed_pending = false;
        p->feeding = reef_plan_feed(p, cursor, &p->feed);
    }
    unsigned age = (cursor + p->cycle - p->feed.at) % p->cycle;
    if (p->feeding && age >= reef_length(p, p->feed.track)) p->feeding = false;
    unsigned tap_age = 24u;
    if (p->tapping) {
        tap_age = (cursor + p->cycle - p->tap_at) % p->cycle;
        if (tap_age >= 24u) {
            p->tapping = false;
            tap_age = 24u;
        }
    }
    if (!scene_idx(p, idx480, lens, track, tick, p->feeding ? &p->feed : NULL, age, tap_age))
        return false;
    uint8_t *dst = idx480 + (STRIDE - p->height) / 2u * STRIDE + (STRIDE - p->width) / 2u;
    if (tap_age < 24u)
        draw_tap_ripple(p, dst, tap_age);
    if (address)
        caption_idx(dst, p->width, address);
    else {
        p->cursor = cursor;
        p->action = track;
        p->delay = tick;
    }
    return true;
}

/* Zero-extra-RAM in-place expansion from 8-bit index buffer in upper half of frame[480*480] */
static void expand_idx_to_rgb565(const ReefPlayer *p, uint16_t *frame) {
    uint16_t lut[17];
    lut[0] = 0u;
    for (unsigned i = 0; i < 16u; i++) lut[i + 1u] = p->color[i];
    const uint8_t *src = (const uint8_t *)frame + (size_t)STRIDE * STRIDE;
    for (size_t i = 0; i < (size_t)STRIDE * STRIDE; i++) {
        uint8_t v = src[i];
        frame[i] = v <= 16u ? lut[v] : 0u;
    }
}

bool reef_show(ReefPlayer *p, uint16_t *frame, unsigned lens, unsigned track, unsigned tick) {
    if (!frame) return false;
    uint8_t *tmp = (uint8_t *)frame + (size_t)STRIDE * STRIDE;
    memset(tmp, 0, (size_t)STRIDE * STRIDE);
    if (!reef_show_idx(p, tmp, lens, track, tick)) return false;
    expand_idx_to_rgb565(p, frame);
    return true;
}

bool reef_draw(ReefPlayer *p, uint16_t *frame, unsigned lens, uint32_t index, const char *address) {
    if (!frame) return false;
    uint8_t *tmp = (uint8_t *)frame + (size_t)STRIDE * STRIDE;
    memset(tmp, 0, (size_t)STRIDE * STRIDE);
    if (!reef_draw_idx(p, tmp, lens, index, address)) return false;
    expand_idx_to_rgb565(p, frame);
    return true;
}
