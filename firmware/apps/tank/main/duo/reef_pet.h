#pragma once
/*
 * 1.3.0 Living Aquatic Pet Engine — Ethological Utility AI + Live Eyes/Brows + 4-Beat Stories
 * ===========================================================================================
 * Research-grounded believable desktop companion (Freestanding C99, zero malloc, zero <math.h>):
 *   1. Decoupled Parametric Face Controller (Anki Cozmo / Pixar / Eyes Alive 2002):
 *      - Continuous 24 FPS eye tracking (world ecology, partner, tap, food, & Fourth-Wall viewer!)
 *      - Eye-Lead (eyes snap 350-550ms BEFORE body turns/walks), micro-saccades, asymmetric blinks
 *        (fast 80ms close, smooth 170ms open + 18% double-blink + blink-on-gaze-shift)
 *      - Plankton live hollow-chevron Pixar eyebrow (neutral, surprised arch, sly cock, angry V)
 *      - SpongeBob live twin bright-cyan bull's-eye eyes + warm lower-lid smile-squint
 *   2. Ethological Utility AI + Habituation + 45s Grudge/Warmth Memory (Blumberg 96 / Dave Mark):
 *      - Continuous drives (curiosity, scheming, grudge/social, energy), per-action habituation,
 *        Top-3 weighted sampling, and authentic Work-Along desktop rhythm (~60% calm living presence).
 *   3. Explicit 4-Beat Narrative Transitions (Sengers 1998/1999 Expressivator):
 *      - BEAT_NOTICE (Eye-Lead) -> BEAT_ANTICIPATE (Prep/Blink/Turn) -> BEAT_EXECUTE -> BEAT_SETTLE
 *      - Signature Interruption & Failure-Reaction: SpongeBob innocently interrupts Plankton's
 *        secret scheme -> angry V-brow + grumpy retreat + ~45s side-eye grudge -> comfort heals!
 *   4. Grounded 1:1 Foot-Locked Silhouettes: ZERO pixel warp, ZERO levitation, ZERO moonwalk!
 */
#include <stdbool.h>
#include <stdint.h>
#include "reef_world.h"
#include "reef_clips.h"

/* Autonomous guest visit lifecycle (Plankton solo <-> SpongeBob walk-in/duo/walk-out!) */
enum {
    SB_AWAY     = 0, /* Plankton solo: full-tank roaming across [58..228]! */
    SB_ENTERING = 1, /* SpongeBob walks smoothly IN from right edge (face=-1) */
    SB_HERE     = 2, /* Full co-star duo living aquarium */
    SB_LEAVING  = 3, /* Warm farewell wave -> turn RIGHT (face=+1) -> walk OUT right! */
};

/* High-level Utility AI actions (8 distinct ethological behaviors) */
enum {
    ACT_REST         = 0, /* Serene Work-Along living presence (continuous eye-tracking + blinks) */
    ACT_VIEWER_PEEK  = 1, /* Fourth-Wall Eye Contact: look straight out the glass at the viewer! */
    ACT_ECO_GAZE     = 2, /* Spot live Jellyfish / Seahorse / Crab / Shrimp -> stroll & observe */
    ACT_BUBBLE_PLAY  = 3, /* Plankton: tiptoe beside rising air bubble, gaze up & reach */
    ACT_SCHEME       = 4, /* Plankton: hatch secret plan (can be interrupted by SB -> 45s grudge!) */
    ACT_BUDDY_CHAT   = 5, /* Warm companion social exchange (greet/invite/proud/bow/applause) */
    ACT_STROLL       = 6, /* Unhurried scenic seabed walk to a fresh spot */
    ACT_SULK_RECOVER = 7, /* PK: grumpy retreat + side-eye grudge | SB: puzzled -> offer comfort */
    ACT_COUNT        = 8,
};

/* Explicit 4-Beat Narrative Structure (Sengers Expressivator + Pixar Eye-Lead) */
enum {
    BEAT_NOTICE     = 0, /* Eyes snap FIRST (Eye-Lead 0.35-0.55s) before body moves! */
    BEAT_ANTICIPATE = 1, /* Blink-on-gaze-shift + emotional brow/lid prep + optional PET_TURN */
    BEAT_EXECUTE    = 2, /* Grounded foot-locked locomotion & expressive full-body gesture */
    BEAT_SETTLE     = 3, /* Emotional afterglow before settling gently into ACT_REST */
};

/* Legacy/display macro states (for clean telemetry & tap/feed overrides) */
enum {
    PET_DRIFT       = 0,
    PET_STROLL      = 1,
    PET_BUBBLE_PLAY = 2,
    PET_ECO_WATCH   = 3,
    PET_FOLLOW      = 4,
    PET_SOCIAL      = 5,
    PET_TURN        = 6,
    PET_TAP_REACT   = 7,
    PET_FEED_CHASE  = 8,
    PET_VIEWER_PEEK = 9,
    PET_SULK        = 10,
};

/* Attention target modes for real-time eye tracking */
enum {
    ATTN_WORLD    = 0, /* Track live world coordinate (attn_x, attn_y) */
    ATTN_VIEWER   = 1, /* Fourth-Wall eye contact looking straight out of the glass! */
    ATTN_PARTNER  = 2, /* Track companion's face continuously */
    ATTN_SIDE_EYE = 3, /* Grudge suspicious glare sideways toward companion */
};

/* Active one-shot full-body gesture clip IDs */
enum {
    PCLIP_NONE = 0,
    PCLIP_BLINK,
    PCLIP_TURN_R2L,
    PCLIP_TURN_L2R,
    PCLIP_LOOKUP,
    PCLIP_PEER,
    PCLIP_SCHEME,
    PCLIP_PROUD,
    PCLIP_BOW,
    PCLIP_SHY,
    PCLIP_REACH,
    PCLIP_STARTLE,
    PCLIP_SCAN,
    /* SpongeBob clips */
    SCLIP_NOD,
    SCLIP_PUZZLED,
    SCLIP_APPLAUSE,
    SCLIP_OFFER,
    SCLIP_EXPLAIN,
    SCLIP_INVITE,
    SCLIP_GREET,
    SCLIP_WORRY,
    SCLIP_CHEER,
    SCLIP_BLOW,
    SCLIP_JELLY,
};

typedef struct {
    /* Grounded foot-locked kinematics (y always grounded = 0!) */
    float     x;
    float     vx;
    float     target_x;
    int8_t    face;
    int8_t    want_face;
    /* High-level Utility AI + 4-Beat state */
    uint8_t   state;           /* PET_* (also telemetry state) */
    uint8_t   next_state;      /* State to enter after PET_TURN finishes */
    uint8_t   action;          /* ACT_* currently executing */
    uint8_t   beat;            /* BEAT_NOTICE / ANTICIPATE / EXECUTE / SETTLE */
    uint16_t  beat_age;
    uint16_t  beat_dur;
    uint16_t  state_age;
    uint16_t  state_timer;
    /* Full-body clip playback */
    uint8_t   clip;
    uint16_t  clip_tick;
    uint16_t  walk_tick;
    bool      use_tiptoe;
    uint8_t   eco_kind;        /* 0=none, 1=bubble, 2=jelly, 3=seahorse, 4=crab, 5=shrimp */
    uint8_t   social_sub;      /* Sub-variant for ACT_BUDDY_CHAT / ACT_SULK_RECOVER */
    /* Ethological continuous drives [0..1] & per-action habituation */
    float     d_curiosity;
    float     d_scheme_soc;    /* PK: scheming drive | SB: social affection drive */
    float     d_grudge_warm;   /* PK: 45s grudge memory [0..1] | SB: warmth [0..1] */
    float     d_energy;
    float     hab[ACT_COUNT];
    /* Live Decoupled Face Rig + Cat-Ear Antennae + Expressive Mouth + Micro-Fidgets */
    RwFaceRig face_rig;        /* Live rendered rig passed directly to reef_world_draw_*_face! */
    float     tgt_lid_top;
    float     tgt_lid_bot;
    float     tgt_brow_lift;
    float     tgt_brow_tilt;
    float     tgt_brow_asym;
    float     tgt_pupil_sc;
    float     tgt_ant_l;       /* Plankton back antenna posture (-1..+1) */
    float     tgt_ant_r;       /* Plankton front antenna posture (-1..+1) */
    float     ant_tw_l;        /* Decaying cat-ear twitch impulse */
    float     ant_tw_r;
    uint16_t  ant_tw_cd;       /* Ticks until next organic antenna flick */
    uint8_t   mouth_mode;      /* RW_MOUTH_* */
    uint16_t  mouth_timer;     /* Remaining ticks holding non-neutral mouth expression */
    uint8_t   yawn_ticks;      /* Smooth cozy yawn animation countdown (24..0) */
    uint16_t  yawn_cd;         /* Cooldown so yawns stay natural (~18-28s apart) */
    uint8_t   blow_ticks;      /* Legacy countdown (kept 0; replaced by SCLIP_BLOW wand routine!) */
    uint8_t   blow_style;      /* Finale bubble style for SCLIP_BLOW: 1=giant rainbow, 2=heart bubble */
    uint16_t  blow_cd;         /* Cooldown between bubble-wand shows */
    uint8_t   nap_stage;       /* 1.4.8 Dir B: 0=awake, 1=drowsy settle, 2=deep sleep + snot-bubble */
    uint16_t  nap_age;         /* Ticks elapsed in current nap_stage */
    uint16_t  nap_dur;         /* Target deep-sleep ticks before natural refreshed wake-up */
    uint16_t  nap_cd;          /* Cooldown between autonomous naps */
    uint8_t   sleep_pop_age;   /* 0=none, 1..9=causal wake-up snot-bubble pop burst! */
    uint8_t   whistle_ticks;   /* PK caught-peeking innocent whistling countdown (28..0) */
    uint16_t  fidget_cd;       /* High-frequency micro-fidget timer (22..52 ticks!) */
    uint8_t   last_fidget;     /* Avoid repeating same micro-fidget twice in a row */
    uint8_t   attn_mode;       /* ATTN_* */
    float     attn_x, attn_y;  /* Live world gaze target in logical (300x308) coordinates */
    float     sacc_ox, sacc_oy;/* Eyes Alive micro-saccade fixation offset */
    uint16_t  sacc_cd;
    uint16_t  blink_cd;
    uint8_t   blink_stage;     /* 0=open, 1..7=asymmetric fast-close/slow-open curve */
    uint8_t   double_blink;
    /* Resolved 1-based AQD6 sprite ID, zero-cost horizontal mirror flag & grounded stride envelope */
    float     loco_spd;        /* Smooth ease-in / ease-out locomotion speed envelope */
    float     ant_drag;        /* Internal mood/inertia state */
    float     ant_drag_v;
    uint8_t   walk_settle;     /* Post-walk contact-frame gather ticks (eliminates wide-leg snap) */
    bool      sprite_flip;     /* Zero-cost AQD6 runtime horizontal mirror flag */
    uint16_t  sprite_id;
    bool      is_breath;
    bool      face_rig_ok;
} PetActor;

typedef struct {
    float   x, y;
    float   vx, vy;
    float   r;
    float   r_max;
    uint8_t kind;              /* 0=glossy bubble, 1=giant wobbling iridescent, 2=heart bubble */
    uint8_t age;
    uint8_t pop_age;           /* 0=floating, 1..9=pop sparkle burst */
    bool    active;
} PetSoapBubble;

typedef struct {
    float    x, y;
    float    vy;
    uint16_t spawn_tick;
    uint8_t  pop_age;
    bool     active;
    bool     caught;
    bool     for_sb;
} PetPellet;

typedef struct {
    uint32_t  rng;
    uint32_t  step_count;
    uint32_t  last_index;
    bool      seeded;
    PetActor  pk;
    PetActor  sb;
    uint8_t   sb_presence;        /* SB_AWAY / SB_ENTERING / SB_HERE / SB_LEAVING */
    uint8_t   sb_leave_stage;     /* 0=farewell wave, 1=turn right, 2=walk out right */
    uint16_t  visit_timer;        /* Ticks remaining in SB_AWAY or SB_HERE */
    uint8_t   caught_stage;       /* 0=none, 1=PK sneaking peek, 2=SB catches & waves! */
    uint8_t   caught_timer;
    uint16_t  caught_cd;
    int8_t    affinity;
    uint16_t  social_cd;
    uint16_t  eco_cd;
    uint16_t  viewer_cd;
    bool      scheme_interrupted; /* Latches interruption story until SB reacts! */
    uint16_t  grudge_cooldown;
    /* Telemetry counters (useful for verification!) */
    uint16_t  stat_viewer_peeks;
    uint16_t  stat_grudge_events;
    uint16_t  stat_eye_leads;
    uint16_t  stat_sb_visits;
    uint16_t  stat_sb_leaves;
    uint16_t  stat_fidgets;
    uint16_t  stat_soap_blown;
    uint16_t  stat_caught_peeks;
    uint16_t  stat_bgm_grooves;
    uint16_t  stat_sb_right_acts;
    uint16_t  stat_world_events;
    uint16_t  stat_jelly_nets;
    uint16_t  stat_holo_schemes;
    uint16_t  stat_naps;
    uint16_t  stat_naps_woken;
    /* 1.4.8 Direction A2: Plankton Secret Formula Hologram Blueprint & Short-Circuit Shatter */
    uint8_t   holo_burst_age;
    float     holo_x, holo_y;
    /* 1.4.5 Real-time BGM Musical Groove state */
    bool      bgm_on;
    uint16_t  bgm_note_cd;
    /* 1.4.6 Two-Way Causal Ecology & Interactive Landmarks state */
    RwWorldFx wfx;
    /* 1.4.7 Live interactive soap bubbles blown from SpongeBob's bubble wand! */
    PetSoapBubble soap[6];
    /* Live thought cloud & comic emote state */
    uint8_t   th_code;
    uint8_t   th_next;
    uint16_t  th_age;
    uint16_t  th_icon_age;
    uint16_t  th_rem;
    uint16_t  th_next_dur;
    uint16_t  th_cd;
    /* Live tap-glass reaction */
    uint8_t   tap_x, tap_y;
    uint16_t  tap_age;
    bool      tap_active;
    /* Live physics feeding (3 sinking pellets) */
    PetPellet pellets[3];
    uint16_t  feed_age;
    bool      feed_active;
} ReefPet;

/* ---- Deterministic LCG helpers ---- */

static inline uint32_t pet_rand(ReefPet *pt) {
    pt->rng = pt->rng * 1664525u + 1013904223u;
    return pt->rng;
}

static inline int pet_range(ReefPet *pt, int lo, int hi) {
    if (hi <= lo) return lo;
    return lo + (int)((pet_rand(pt) >> 8) % (uint32_t)(hi - lo + 1));
}

static inline float pet_randf(ReefPet *pt, float lo, float hi) {
    return lo + (float)(pet_rand(pt) >> 8) * (1.0f / 16777216.0f) * (hi - lo);
}

/* ---- Thought Cloud / Comic Emote Emitter ---- */

static inline void pet_emit_thought(ReefPet *pt, uint8_t code, uint16_t dur,
                                    uint8_t morph_to, uint16_t morph_dur, bool force) {
    if (!force && (pt->th_code != 0u || pt->th_cd > 0u)) return;
    bool same_cloud = (pt->th_code != 0u &&
                       rw_thought_cloud_group(pt->th_code) == 1u &&
                       rw_thought_cloud_group(code) == 3u);
    pt->th_code = code;
    pt->th_rem = dur;
    pt->th_next = morph_to;
    pt->th_next_dur = morph_dur;
    if (!same_cloud) pt->th_age = 0u;
    pt->th_icon_age = 0u;
}

static inline void pet_step_thought(ReefPet *pt) {
    if (pt->th_cd > 0u) pt->th_cd--;
    if (!pt->th_code) return;
    pt->th_age++;
    pt->th_icon_age++;
    if (pt->th_rem > 1u) {
        pt->th_rem--;
        return;
    }
    if (pt->th_next) {
        pt->th_code = pt->th_next;
        pt->th_rem = pt->th_next_dur;
        pt->th_next = 0u;
        pt->th_next_dur = 0u;
        pt->th_icon_age = 0u;
        return;
    }
    pt->th_code = 0u;
    pt->th_rem = 0u;
    pt->th_age = 0u;
    pt->th_icon_age = 0u;
    pt->th_cd = (uint16_t)pet_range(pt, 56, 104);
}

static inline void pet_trigger_blink(PetActor *a, bool allow_double, ReefPet *pt) {
    if (a->blink_stage == 0u) {
        a->blink_stage = 1u;
        a->double_blink = (allow_double && pet_range(pt, 0, 99) < 18) ? 1u : 0u;
    }
}

static inline void pet_set_mouth(PetActor *a, uint8_t mode, uint16_t dur) {
    a->mouth_mode = mode;
    a->mouth_timer = dur;
}

static inline void pet_start_nap(ReefPet *pt, PetActor *a, bool is_pk) {
    a->nap_stage = 1u;
    a->nap_age = 0u;
    a->nap_dur = (uint16_t)pet_range(pt, 96, 132);
    a->nap_cd = (uint16_t)pet_range(pt, is_pk ? 270 : 340, is_pk ? 420 : 500);
    a->vx = 0.0f;
    a->clip = PCLIP_NONE;
    a->clip_tick = 0u;
    a->action = ACT_REST;
    a->state = PET_DRIFT;
    a->beat = BEAT_EXECUTE;
    a->yawn_ticks = 18u;
    a->whistle_ticks = 0u;
    a->tgt_lid_top = 0.58f;
    pt->stat_naps++;
}

static inline void pet_wake_actor(ReefPet *pt, PetActor *a, bool is_pk,
                                  bool startled, float look_x, float look_y) {
    if (a->nap_stage == 0u) return;
    bool had_bubble = (a->nap_stage == 2u);
    a->nap_stage = 0u;
    a->nap_age = 0u;
    a->yawn_ticks = 0u;
    a->d_energy = rw_maxf(a->d_energy, 0.92f);
    a->tgt_lid_top = 0.0f;
    a->face_rig.lid_top = 0.0f;
    if (had_bubble) a->sleep_pop_age = 1u;
    if (startled) {
        pt->stat_naps_woken++;
        a->attn_mode = ATTN_WORLD;
        a->attn_x = look_x;
        a->attn_y = look_y;
        pet_trigger_blink(a, true, pt);
        if (a->state != PET_TURN && !pt->feed_active && !pt->tap_active) {
            a->clip = is_pk ? PCLIP_STARTLE : SCLIP_PUZZLED;
            a->clip_tick = 0u;
            a->state_timer = 34u;
            a->fidget_cd = 28u;
            pet_emit_thought(pt, is_pk ? RW_TH_PK_EXCLAIM : RW_TH_SB_EXCLAIM, 22u, 0u, 0u, true);
        }
    } else {
        pet_trigger_blink(a, true, pt);
        if (a->state != PET_TURN && a->clip == PCLIP_NONE) {
            a->clip = is_pk ? PCLIP_PROUD : SCLIP_NOD;
            a->clip_tick = 0u;
        }
        a->state_timer = 32u;
        a->fidget_cd = 26u;
    }
}

static inline void pet_set_bgm(ReefPet *pt, bool on) {
    if (pt->bgm_on == on) return;
    pt->bgm_on = on;
    if (on) {
        /* Upbeat Bikini Bottom radio pops any sleeping snot-bubble & wakes characters into groove! */
        if (pt->pk.nap_stage > 0u) pet_wake_actor(pt, &pt->pk, true, true, pt->pk.x + 20.0f, 68.0f);
        if (pt->sb.nap_stage > 0u) pet_wake_actor(pt, &pt->sb, false, true, pt->sb.x - 20.0f, 68.0f);
        pt->stat_bgm_grooves++;
        pt->pk.ant_tw_l = 0.92f;
        pt->pk.ant_tw_r = 0.88f;
        pt->bgm_note_cd = 18u;
        /* Happy Bikini Bottom music invites SpongeBob to stroll in sooner! */
        if (pt->sb_presence == SB_AWAY && pt->visit_timer > 96u) {
            pt->visit_timer = 96u;
        }
    }
}

/* Smooth ease-in/out + stance-foot push-off stride modulation (mean = 1.0x, zero 12Hz judder!) */
static inline void pet_drive_walk(PetActor *a, int8_t dir, float nom_spd,
                                  float rem_dist, bool brake_at_end, bool is_pk) {
    float tgt = nom_spd;
    if (brake_at_end && rem_dist < 14.0f) {
        tgt *= rw_clampf(rem_dist * (1.0f / 14.0f), 0.34f, 1.0f);
    }
    if (a->loco_spd < 0.28f * tgt) a->loco_spd = 0.28f * tgt;
    a->loco_spd += (tgt - a->loco_spd) * 0.34f;

    float mod;
    if (is_pk && a->use_tiptoe) {
        float ph = ((float)(a->walk_tick % 17u) + 0.5f) * (RW_TAU * (1.0f / 17.0f)) - 0.80f;
        mod = 1.0f + 0.28f * rw_sinf(ph);
    } else if (is_pk) {
        float ph = ((float)(a->walk_tick % 14u) + 0.5f) * (RW_TAU * (1.0f / 14.0f)) - 0.60f;
        mod = 1.0f + 0.22f * rw_sinf(ph);
    } else {
        float ph = ((float)(a->walk_tick % 10u) + 0.5f) * (RW_TAU * (1.0f / 10.0f)) - 0.50f;
        mod = 1.0f + 0.20f * rw_sinf(ph);
    }
    float step = a->loco_spd * mod;
    if (brake_at_end && step > rem_dist) step = rem_dist;
    a->vx = (float)dir * step;
    a->x += a->vx;
    a->walk_settle = 3u;
}

static inline bool pet_walk_frame_compact(bool is_pk, bool tiptoe, unsigned idx) {
    if (is_pk && tiptoe) return (idx <= 2u) || (idx >= 14u && idx <= 16u) || (idx >= 28u);
    if (is_pk)           return (idx <= 5u) || (idx >= 12u && idx <= 17u) || (idx >= 25u);
    return (idx <= 1u) || (idx >= 10u && idx <= 14u);
}

static inline void pet_spawn_soap_ex(ReefPet *pt, float x, float y, float vx, float vy,
                                     float r0, float r_max, uint8_t kind) {
    for (int i = 0; i < 6; i++) {
        if (!pt->soap[i].active) {
            pt->soap[i] = (PetSoapBubble){
                .x = x, .y = y, .vx = vx, .vy = vy,
                .r = r0, .r_max = r_max, .kind = kind,
                .age = 0u, .pop_age = 0u, .active = true,
            };
            pt->stat_soap_blown++;
            return;
        }
    }
}

static inline void pet_spawn_soap(ReefPet *pt, float x, float y, float vx, float vy) {
    pet_spawn_soap_ex(pt, x, y, vx, vy, 2.2f, 3.8f, 0u);
}

static inline void pet_start_sb_blow(ReefPet *pt) {
    PetActor *sb = &pt->sb;
    sb->clip = SCLIP_BLOW;
    sb->clip_tick = 0u;
    sb->blow_ticks = 0u;
    /* 40% chance of a pink-cyan Heart Bubble when warm/happy or BGM on, else Giant Iridescent Bubble! */
    sb->blow_style = ((sb->d_grudge_warm > 0.68f || pt->bgm_on) && pet_range(pt, 0, 4) < 2) ? 2u : 1u;
    sb->blow_cd = (uint16_t)pet_range(pt, 160, 260);
    sb->tgt_lid_bot = 0.28f;
}

static inline void pet_spawn_spores(ReefPet *pt, float x, float y, int count) {
    int spawned = 0;
    for (int i = 0; i < RW_MAX_SPORES && spawned < count; i++) {
        if (!pt->wfx.spores[i].active) {
            pt->wfx.spores[i] = (RwSpore){
                .x    = x + pet_randf(pt, -8.0f, 8.0f),
                .y    = y + pet_randf(pt, -6.0f, 6.0f),
                .vx   = pet_randf(pt, -0.55f, 0.55f),
                .vy   = -pet_randf(pt, 0.55f, 0.92f),
                .age  = 0u,
                .life = (uint8_t)pet_range(pt, 54, 82),
                .col  = (spawned & 1) ? RW_C_YELLOW : RW_C_CYAN,
                .active = true,
            };
            spawned++;
        }
    }
    if (spawned > 0) pt->stat_world_events++;
}

/* ---- Initialization ---- */

static inline void pet_init(ReefPet *pt, uint32_t seed) {
    *pt = (ReefPet){
        .rng = seed ? seed : 0x51a7c0deu,
        .seeded = true,
        .pk = {
            .x = 128.0f, .target_x = 128.0f,
            .face = 1, .want_face = 1,
            .state = PET_DRIFT, .action = ACT_REST, .beat = BEAT_EXECUTE,
            .state_timer = 26u, .beat_dur = 26u,
            .d_curiosity = 0.62f, .d_scheme_soc = 0.68f, .d_grudge_warm = 0.0f, .d_energy = 0.88f,
            .face_rig = { .brow_tilt = 0.56f, .pupil_sc = 1.0f },
            .tgt_brow_tilt = 0.56f, .tgt_pupil_sc = 1.0f,
            .ant_tw_cd = 18u, .yawn_cd = 200u, .nap_cd = 148u, .fidget_cd = 20u,
            .attn_mode = ATTN_WORLD, .attn_x = 190.0f, .attn_y = 148.0f,
            .sacc_cd = 20u, .blink_cd = 38u,
            .sprite_id = CLIP_PK_HOME_R, .face_rig_ok = true,
        },
        .sb = {
            .x = 348.0f, .target_x = 212.0f,
            .face = -1, .want_face = -1,
            .state = PET_DRIFT, .action = ACT_REST, .beat = BEAT_EXECUTE,
            .state_timer = 24u, .beat_dur = 24u,
            .d_curiosity = 0.54f, .d_scheme_soc = 0.66f, .d_grudge_warm = 0.74f, .d_energy = 0.90f,
            .face_rig = { .pupil_sc = 1.0f },
            .tgt_pupil_sc = 1.0f,
            .yawn_cd = 240u, .nap_cd = 310u, .fidget_cd = 22u,
            .attn_mode = ATTN_PARTNER, .attn_x = 110.0f, .attn_y = 170.0f,
            .sacc_cd = 26u, .blink_cd = 48u,
            .sprite_id = CLIP_SB_HOME_L, .face_rig_ok = false,
        },
        .sb_presence = SB_AWAY,
        .visit_timer = 340u, /* ~14s initial Plankton solo roaming -> then SpongeBob visits! */
        .caught_cd = 120u,
        .affinity = 1,
        .social_cd = 36u,
        .eco_cd = 24u,
        .viewer_cd = 22u,
        .th_cd = 20u,
    };
}

/* ---- Clip Tables ---- */

static inline unsigned pet_pk_clip_len(uint8_t clip) {
    switch (clip) {
        case PCLIP_BLINK:    return 16u;
        case PCLIP_TURN_R2L: return 16u;
        case PCLIP_TURN_L2R: return 16u;
        case PCLIP_LOOKUP:   return 35u;
        case PCLIP_PEER:     return 38u;
        case PCLIP_SCHEME:   return 56u;
        case PCLIP_PROUD:    return 26u;
        case PCLIP_BOW:      return 34u;
        case PCLIP_SHY:      return 29u;
        case PCLIP_REACH:    return 33u;
        case PCLIP_STARTLE:  return 26u;
        case PCLIP_SCAN:     return 48u;
        default:             return 0u;
    }
}

static inline uint16_t pet_pk_clip_frame(uint8_t clip, int8_t face, unsigned idx, bool *out_flip) {
    if (out_flip) *out_flip = false;
    unsigned len = pet_pk_clip_len(clip);
    if (!len) return face > 0 ? CLIP_PK_HOME_R : CLIP_PK_HOME_L;
    if (idx >= len) idx = len - 1u;
    switch (clip) {
        case PCLIP_BLINK:    return face > 0 ? CLIP_PK_BLINK_R[idx] : CLIP_PK_BLINK_L[idx];
        case PCLIP_TURN_R2L: return CLIP_PK_TURN_R2L[idx];
        case PCLIP_TURN_L2R: return CLIP_PK_TURN_L2R[idx];
        case PCLIP_LOOKUP:   return face > 0 ? CLIP_PK_LOOKUP_R[idx] : CLIP_PK_LOOKUP_L[idx];
        case PCLIP_PEER:     return face > 0 ? CLIP_PK_PEER_R[idx] : CLIP_PK_PEER_L[idx];
        case PCLIP_SCHEME:   if (out_flip) *out_flip = (face < 0); return CLIP_PK_SCHEME_R[idx];
        case PCLIP_PROUD:    if (out_flip) *out_flip = (face < 0); return CLIP_PK_PROUD_R[idx];
        case PCLIP_BOW:      return face > 0 ? CLIP_PK_BOW_R[idx] : CLIP_PK_BOW_L[idx];
        case PCLIP_SHY:      if (out_flip) *out_flip = (face < 0); return CLIP_PK_SHY_R[idx];
        case PCLIP_REACH:    return face > 0 ? CLIP_PK_REACH_R[idx] : CLIP_PK_REACH_L[idx];
        case PCLIP_STARTLE:  return face > 0 ? CLIP_PK_STARTLE_R[idx] : CLIP_PK_STARTLE_L[idx];
        case PCLIP_SCAN:     if (out_flip) *out_flip = (face < 0); return CLIP_PK_SCAN_R[idx];
        default:             return face > 0 ? CLIP_PK_HOME_R : CLIP_PK_HOME_L;
    }
}

static inline unsigned pet_sb_clip_len(uint8_t clip) {
    switch (clip) {
        case PCLIP_TURN_L2R: return 6u;
        case PCLIP_TURN_R2L: return 6u;
        case SCLIP_NOD:      return 13u;
        case SCLIP_PUZZLED:  return 31u;
        case SCLIP_APPLAUSE: return 26u;
        case SCLIP_OFFER:    return 25u;
        case SCLIP_EXPLAIN:  return 23u;
        case SCLIP_INVITE:   return 25u;
        case SCLIP_GREET:    return 27u;
        case SCLIP_WORRY:    return 26u;
        case SCLIP_CHEER:    return 57u;
        case SCLIP_BLOW:     return 38u;
        case SCLIP_JELLY:    return 38u;
        default:             return 0u;
    }
}

static inline uint16_t pet_sb_clip_frame(uint8_t clip, int8_t face, unsigned idx, bool *out_flip) {
    if (out_flip) *out_flip = false;
    unsigned len = pet_sb_clip_len(clip);
    if (!len) return face > 0 ? CLIP_SB_HOME_R : CLIP_SB_HOME_L;
    if (idx >= len) idx = len - 1u;
    switch (clip) {
        case PCLIP_TURN_L2R: return CLIP_SB_TURN_L2R[idx];
        case PCLIP_TURN_R2L: return CLIP_SB_TURN_R2L[idx];
        case SCLIP_NOD:      return face > 0 ? CLIP_SB_NOD_R[idx] : CLIP_SB_NOD_L[idx];
        case SCLIP_PUZZLED:  if (out_flip) *out_flip = (face > 0); return CLIP_SB_PUZZLED_L[idx];
        case SCLIP_APPLAUSE: if (out_flip) *out_flip = (face > 0); return CLIP_SB_APPLAUSE_L[idx];
        case SCLIP_OFFER:    if (out_flip) *out_flip = (face > 0); return CLIP_SB_OFFER_L[idx];
        case SCLIP_EXPLAIN:  if (out_flip) *out_flip = (face > 0); return CLIP_SB_EXPLAIN_L[idx];
        case SCLIP_INVITE:   if (out_flip) *out_flip = (face > 0); return CLIP_SB_INVITE_L[idx];
        case SCLIP_GREET:    if (out_flip) *out_flip = (face > 0); return CLIP_SB_GREET_L[idx];
        case SCLIP_WORRY:    if (out_flip) *out_flip = (face > 0); return CLIP_SB_WORRY_L[idx];
        case SCLIP_CHEER:    if (out_flip) *out_flip = (face > 0); return CLIP_SB_CHEER_L[idx];
        case SCLIP_BLOW:     if (out_flip) *out_flip = (face > 0); return CLIP_SB_BLOW_L[idx];
        case SCLIP_JELLY:    if (out_flip) *out_flip = (face > 0); return CLIP_SB_JELLY_L[idx];
        default:             return face > 0 ? CLIP_SB_HOME_R : CLIP_SB_HOME_L;
    }
}

static inline bool pet_request_face(PetActor *a, int8_t dir, uint8_t after_state, ReefPet *pt) {
    if (a->face == dir) return false;
    a->vx = 0.0f;
    a->want_face = dir;
    a->next_state = after_state;
    a->state = PET_TURN;
    a->state_age = 0u;
    a->clip = (dir > 0) ? PCLIP_TURN_L2R : PCLIP_TURN_R2L;
    a->clip_tick = 0u;
    /* Blink-on-gaze-shift (natural human/Pixar head turn cue!) */
    pet_trigger_blink(a, false, pt);
    return true;
}

/* ---- Top-3 Temperature-Weighted Utility Sampler (Dave Mark Utility AI) ---- */

static inline uint8_t pet_pick_top3(ReefPet *pt, const float scores[ACT_COUNT]) {
    int idx[3] = { ACT_REST, ACT_REST, ACT_REST };
    float val[3] = { -1.0f, -1.0f, -1.0f };
    for (int i = 0; i < ACT_COUNT; i++) {
        float s = scores[i];
        if (s <= 0.01f) continue;
        if (s > val[0]) {
            val[2] = val[1]; idx[2] = idx[1];
            val[1] = val[0]; idx[1] = idx[0];
            val[0] = s;      idx[0] = i;
        } else if (s > val[1]) {
            val[2] = val[1]; idx[2] = idx[1];
            val[1] = s;      idx[1] = i;
        } else if (s > val[2]) {
            val[2] = s;      idx[2] = i;
        }
    }
    float w0 = val[0] > 0.0f ? val[0] * val[0] : 0.0f;
    float w1 = val[1] > 0.0f ? val[1] * val[1] : 0.0f;
    float w2 = val[2] > 0.0f ? val[2] * val[2] : 0.0f;
    float sum = w0 + w1 + w2;
    if (sum <= 0.0001f) return ACT_REST;
    float r = pet_randf(pt, 0.0f, sum);
    if (r < w0) return (uint8_t)idx[0];
    if (r < w0 + w1) return (uint8_t)idx[1];
    return (uint8_t)idx[2];
}

static inline void pet_record_hab(PetActor *a, uint8_t act) {
    if (act < ACT_COUNT) {
        a->hab[act] = rw_minf(1.0f, a->hab[act] + (act == ACT_REST ? 0.25f : 0.58f));
    }
}

/* ---- Live Events: Tap-Glass & Grounded Physics Feeding ---- */

static inline void pet_start_sb_enter(ReefPet *pt) {
    pt->sb_presence = SB_ENTERING;
    pt->sb_leave_stage = 0u;
    pt->stat_sb_visits++;
    pt->sb.x = 346.0f;
    pt->sb.vx = 0.0f;
    pt->sb.face = -1;
    pt->sb.want_face = -1;
    pt->sb.state = PET_STROLL;
    pt->sb.action = ACT_STROLL;
    pt->sb.beat = BEAT_EXECUTE;
    pt->sb.clip = PCLIP_NONE;
    pt->sb.clip_tick = 0u;
    pt->sb.walk_tick = 0u;
    pt->sb.target_x = rw_clampf(pt->pk.x + 116.0f, 184.0f, 224.0f);
    pt->sb.attn_mode = ATTN_PARTNER;
    pt->sb.tgt_lid_top = 0.0f; pt->sb.tgt_lid_bot = 0.24f; pt->sb.tgt_pupil_sc = 1.06f;

    /* Plankton notices his friend approaching from the right glass (Eye-Lead!) */
    pt->pk.attn_mode = ATTN_WORLD;
    pt->pk.attn_x = 296.0f;
    pt->pk.attn_y = 140.0f;
    pt->pk.tgt_brow_lift = 1.8f;
    pt->pk.tgt_brow_tilt = -0.35f;
    pt->pk.tgt_pupil_sc = 1.10f;
    pt->pk.tgt_ant_l = 0.95f;
    pt->pk.tgt_ant_r = 0.95f;
    pet_set_mouth(&pt->pk, RW_MOUTH_GASP, 18u);
    pt->stat_eye_leads++;
    if (!pt->feed_active && !pt->tap_active) {
        pet_emit_thought(pt, RW_TH_PK_EXCLAIM, 18u, RW_TH_PK_FRIEND, 34u, true);
    }
}

static inline void pet_on_tap(ReefPet *pt, uint8_t tx, uint8_t ty) {
    if (pt->pk.nap_stage > 0u) pet_wake_actor(pt, &pt->pk, true, true, (float)tx, (float)ty);
    if (pt->sb.nap_stage > 0u) pet_wake_actor(pt, &pt->sb, false, true, (float)tx, (float)ty);
    if (pt->pk.clip == PCLIP_SCHEME) {
        pt->holo_burst_age = 1u;
    }
    pt->tap_x = tx;
    pt->tap_y = ty;
    pt->tap_age = 0u;
    pt->tap_active = true;

    pt->pk.vx = 0.0f;
    pt->pk.state = PET_TAP_REACT;
    pt->pk.state_age = 0u;
    pt->pk.state_timer = 58u;
    pt->pk.clip = PCLIP_STARTLE;
    pt->pk.clip_tick = 0u;
    pt->pk.attn_mode = ATTN_WORLD;
    pt->pk.attn_x = (float)tx;
    pt->pk.attn_y = (float)ty;
    pt->pk.tgt_brow_lift = 2.4f;
    pt->pk.tgt_brow_tilt = -0.60f;
    pt->pk.tgt_lid_top = 0.0f;
    pt->pk.tgt_pupil_sc = 1.14f;
    pt->pk.tgt_ant_l = 0.95f;
    pt->pk.tgt_ant_r = 0.95f;
    pet_set_mouth(&pt->pk, RW_MOUTH_GASP, 24u);

    if (pt->sb_presence == SB_HERE) {
        pt->sb.vx = 0.0f;
        pt->sb.state = PET_TAP_REACT;
        pt->sb.state_age = 0u;
        pt->sb.state_timer = 56u;
        pt->sb.attn_mode = ATTN_WORLD;
        pt->sb.attn_x = (float)tx;
        pt->sb.attn_y = (float)ty;
        pt->sb.tgt_lid_top = 0.0f;
        pt->sb.tgt_lid_bot = 0.0f;
        pt->sb.tgt_pupil_sc = 1.12f;
        /* Unlock bidirectional worry: react directly in current facing direction! */
        pt->sb.clip = SCLIP_WORRY;
        pt->sb.clip_tick = 0u;
        pet_emit_thought(pt, RW_TH_BOTH_EXCLAIM, 22u, 0u, 0u, true);
    } else {
        pet_emit_thought(pt, RW_TH_PK_EXCLAIM, 22u, 0u, 0u, true);
    }
}

static inline void pet_on_feed(ReefPet *pt) {
    if (pt->feed_active) return;
    if (pt->pk.nap_stage > 0u) pet_wake_actor(pt, &pt->pk, true, true, pt->pk.x, 42.0f);
    if (pt->sb.nap_stage > 0u) pet_wake_actor(pt, &pt->sb, false, true, pt->sb.x, 42.0f);
    if (pt->pk.clip == PCLIP_SCHEME) {
        pt->holo_burst_age = 1u;
    }
    pt->feed_active = true;
    pt->feed_age = 0u;
    /* Sharing tasty fish food melts Plankton's grudge! */
    pt->pk.d_grudge_warm *= 0.25f;

    /* If SpongeBob was away or just heading out, tasty fish food invites him right in! */
    if (pt->sb_presence == SB_AWAY || pt->sb_presence == SB_LEAVING) {
        if (pt->sb_presence == SB_AWAY) {
            pet_start_sb_enter(pt);
        } else {
            pt->sb_presence = SB_ENTERING;
            pt->sb_leave_stage = 0u;
            pt->sb.target_x = rw_clampf(pt->pk.x + 116.0f, 184.0f, 224.0f);
            if (pt->sb.face > 0) pet_request_face(&pt->sb, -1, PET_STROLL, pt);
        }
    }

    const bool sb_ready = (pt->sb_presence == SB_HERE);
    float pk_max = sb_ready ? rw_minf(136.0f, pt->sb.x - 104.0f) : 136.0f;
    float mid_pk = rw_clampf(pt->pk.x + 12.0f, 64.0f, pk_max);
    float mid_sb = sb_ready ? rw_clampf(pt->sb.x - 8.0f, 184.0f, 236.0f) : 210.0f;
    pt->pellets[0] = (PetPellet){ .x = mid_pk - 6.0f,  .y = 24.0f, .vy = 1.85f, .spawn_tick = 6u,  .active = false };
    pt->pellets[1] = (PetPellet){ .x = mid_pk + 10.0f, .y = 24.0f, .vy = 1.75f, .spawn_tick = 18u, .active = false };
    pt->pellets[2] = (PetPellet){ .x = mid_sb,         .y = 24.0f, .vy = 1.80f, .spawn_tick = 32u, .active = false, .for_sb = true };

    pt->pk.vx = 0.0f;
    pt->pk.state = PET_FEED_CHASE;
    pt->pk.state_age = 0u;
    pt->pk.state_timer = 178u;
    pt->pk.target_x = mid_pk;
    pt->pk.clip = PCLIP_LOOKUP;
    pt->pk.clip_tick = 0u;
    pt->pk.attn_mode = ATTN_WORLD;
    pt->pk.attn_x = mid_pk;
    pt->pk.attn_y = 42.0f;
    pt->pk.tgt_brow_lift = 1.8f;
    pt->pk.tgt_brow_tilt = -0.35f;

    if (sb_ready) {
        pt->sb.vx = 0.0f;
        pt->sb.state = PET_FEED_CHASE;
        pt->sb.state_age = 0u;
        pt->sb.state_timer = 178u;
        pt->sb.clip = PCLIP_NONE;
        pt->sb.attn_mode = ATTN_WORLD;
        pt->sb.attn_x = mid_sb;
        pt->sb.attn_y = 40.0f;
        pt->sb.tgt_lid_top = 0.0f;
        pt->sb.tgt_lid_bot = 0.16f;
        pt->sb.tgt_pupil_sc = 1.10f;
        if (pt->sb.face > 0) pet_request_face(&pt->sb, -1, PET_FEED_CHASE, pt);
        pet_emit_thought(pt, RW_TH_BOTH_FEED, 32u, 0u, 0u, true);
    } else {
        pet_emit_thought(pt, RW_TH_PK_FEED, 32u, 0u, 0u, true);
    }
}

/* ---- Continuous Live Face Controller (Eyes Alive + Asymmetric Blinks + Expressions) ---- */

static inline void pet_step_face(ReefPet *pt, PetActor *a, const PetActor *other, bool is_pk) {
    /* 1. Asymmetric natural blink curve: fast 2-tick close, 1-tick shut, 4-tick smooth open */
    static const float BLINK_CURVE[8] = { 0.0f, 0.56f, 1.00f, 1.00f, 0.74f, 0.42f, 0.16f, 0.0f };
    if (a->blink_stage > 0u) {
        a->face_rig.blink = BLINK_CURVE[a->blink_stage];
        if (++a->blink_stage >= 8u) {
            a->blink_stage = 0u;
            a->face_rig.blink = 0.0f;
            if (a->double_blink) {
                a->double_blink = 0u;
                a->blink_cd = 6u; /* Adorable crisp second blink 250ms later! */
            }
        }
    } else {
        a->face_rig.blink = 0.0f;
        if (a->blink_cd == 0u) {
            pet_trigger_blink(a, true, pt);
            a->blink_cd = (uint16_t)pet_range(pt, 54, 118); /* Natural 2.2..4.9s stochastic blink */
        } else {
            a->blink_cd--;
        }
    }

    /* 2. Eyes Alive micro-saccades (tiny natural fixation shifts so eyes NEVER look glassy!) */
    if (a->sacc_cd == 0u) {
        float amp = (a->attn_mode == ATTN_VIEWER) ? 0.28f : 0.62f;
        a->sacc_ox = pet_randf(pt, -amp, amp);
        a->sacc_oy = pet_randf(pt, -amp * 0.85f, amp * 0.85f);
        a->sacc_cd = (uint16_t)pet_range(pt, 16, 48);
    } else {
        a->sacc_cd--;
    }

    /* 3. Compute continuous target pupil offset (tgt_gx, tgt_gy) from live attention! */
    const float eye_x = is_pk ? (a->x + (a->face > 0 ? 5.5f : -6.5f))
                              : (a->x + (a->face < 0 ? -4.8f : 8.8f));
    const float eye_y = is_pk ? 170.0f : 131.0f;
    const float max_gx = is_pk ? 2.85f : 1.80f;
    const float max_gy = is_pk ? 3.40f : 2.00f;

    float tx = 0.0f, ty = 0.0f;
    uint8_t mode = a->attn_mode;
    if (is_pk && pt->sb_presence == SB_AWAY && (mode == ATTN_PARTNER || mode == ATTN_SIDE_EYE)) {
        mode = ATTN_WORLD;
    }
    if (mode == ATTN_VIEWER) {
        /* Fourth-Wall Eye Contact: look straight out the glass right at the viewer! */
        tx = is_pk ? ((a->face > 0) ? -0.35f : 0.35f) : ((a->face < 0) ? 0.25f : -0.25f);
        ty = -0.15f;
    } else if (mode == ATTN_SIDE_EYE) {
        /* Suspicious side-eye glare strictly toward companion! */
        float dir = (other->x >= a->x) ? 1.0f : -1.0f;
        tx = dir * max_gx;
        ty = is_pk ? 0.45f : 0.35f;
    } else {
        float wx = (mode == ATTN_PARTNER) ? other->x : a->attn_x;
        float wy = (mode == ATTN_PARTNER) ? (is_pk ? 131.0f : 170.0f) : a->attn_y;
        float dx = wx - eye_x;
        float dy = wy - eye_y;
        /* Smooth saturating gaze curve: crisp directional read even for mid-distance objects */
        tx = (dx / (34.0f + rw_fabsf(dx))) * max_gx * 1.18f;
        ty = (dy / (36.0f + rw_fabsf(dy))) * max_gy * 1.18f;
    }
    tx = rw_clampf(tx + a->sacc_ox, -max_gx, max_gx);
    ty = rw_clampf(ty + a->sacc_oy, -max_gy, max_gy);

    /* Fast saccadic eye interpolation (0.44 = crisp 70ms biological eye snap!) */
    a->face_rig.gx += (tx - a->face_rig.gx) * 0.44f;
    a->face_rig.gy += (ty - a->face_rig.gy) * 0.44f;

    /* Smooth eyelid & Pixar eyebrow interpolation */
    a->face_rig.lid_top   += (a->tgt_lid_top   - a->face_rig.lid_top)   * 0.24f;
    a->face_rig.lid_bot   += (a->tgt_lid_bot   - a->face_rig.lid_bot)   * 0.24f;
    a->face_rig.brow_lift += (a->tgt_brow_lift - a->face_rig.brow_lift) * 0.26f;
    a->face_rig.brow_tilt += (a->tgt_brow_tilt - a->face_rig.brow_tilt) * 0.24f;
    a->face_rig.brow_asym += (a->tgt_brow_asym - a->face_rig.brow_asym) * 0.24f;
    a->face_rig.pupil_sc  += (a->tgt_pupil_sc  - a->face_rig.pupil_sc)  * 0.22f;

    /* 4. Plankton "Cat-Ear" Live Antennae Physics (twitches + velocity drag + stop-whip + BGM beat!) */
    const float t_sec = (float)pt->step_count * (1.0f / 24.0f);
    const float beat_w = 1.867f * RW_TAU; /* ~112 BPM upbeat Bikini Bottom musical groove */
    if (is_pk) {
        if (a->ant_tw_cd == 0u) {
            int which = pet_range(pt, 0, 2);
            float amp = pet_randf(pt, 0.55f, 0.92f);
            if (which == 0) a->ant_tw_l = amp;
            else if (which == 1) a->ant_tw_r = amp;
            else { a->ant_tw_l = amp * 0.85f; a->ant_tw_r = -amp * 0.45f; }
            a->ant_tw_cd = (uint16_t)pet_range(pt, pt->bgm_on ? 20 : 26, pt->bgm_on ? 46 : 64);
        } else {
            a->ant_tw_cd--;
        }
        a->ant_tw_l *= 0.80f;
        a->ant_tw_r *= 0.80f;

        /* Hydrodynamic stream-back during walks & underdamped forward elastic whip on stop! */
        float move_mag = rw_clampf(rw_fabsf(a->vx) * 0.88f, 0.0f, 1.30f);
        float step_bob = (move_mag > 0.04f)
            ? (0.10f * move_mag * rw_sinf((float)a->walk_tick * (RW_TAU * (1.0f / 14.0f))))
            : 0.0f;
        float drag_tgt = -0.34f * move_mag + step_bob;
        a->ant_drag_v = a->ant_drag_v * 0.72f + (drag_tgt - a->ant_drag) * 0.28f;
        a->ant_drag   = rw_clampf(a->ant_drag + a->ant_drag_v, -0.75f, 0.45f);

        float bgm_l = 0.0f, bgm_r = 0.0f, bgm_sw = 0.0f;
        if (pt->bgm_on && a->d_grudge_warm < 0.30f && a->yawn_ticks == 0u) {
            bgm_l  = 0.22f + 0.24f * rw_sinf(t_sec * beat_w);
            bgm_r  = 0.22f + 0.24f * rw_sinf(t_sec * beat_w - 0.72f);
            bgm_sw = 0.48f * rw_sinf(t_sec * beat_w * 0.5f);
        }

        float al_tgt = rw_clampf(a->tgt_ant_l + a->ant_tw_l + a->ant_drag + bgm_l
                                 + 0.14f * rw_sinf(t_sec * 2.2f), -1.0f, 1.0f);
        float ar_tgt = rw_clampf(a->tgt_ant_r + a->ant_tw_r + a->ant_drag * 0.92f + bgm_r
                                 + 0.14f * rw_sinf(t_sec * 2.5f + 1.4f), -1.0f, 1.0f);
        a->face_rig.ant_l    += (al_tgt - a->face_rig.ant_l) * 0.36f;
        a->face_rig.ant_r    += (ar_tgt - a->face_rig.ant_r) * 0.36f;
        float sw_tgt = (pt->bgm_on && a->d_grudge_warm < 0.30f)
                     ? (bgm_sw + 0.14f * rw_sinf(t_sec * 4.1f))
                     : (0.36f * rw_sinf(t_sec * 1.9f) + 0.18f * rw_sinf(t_sec * 4.3f));
        a->face_rig.ant_sway += (sw_tgt - a->face_rig.ant_sway) * 0.26f;
    } else if (pt->bgm_on && a->yawn_ticks == 0u) {
        /* SpongeBob beams with a gentle beat-synced happy lower-eyelid smile-squint during BGM! */
        float beat_smile = 0.18f + 0.10f * (0.5f + 0.5f * rw_sinf(t_sec * beat_w));
        if (a->face_rig.lid_bot < beat_smile) {
            a->face_rig.lid_bot += (beat_smile - a->face_rig.lid_bot) * 0.24f;
        }
    }

    /* 5. Live Parametric Mouth Animation (Yawn / Blow Soap Bubbles / Whistle / Laugh / Gasp / Scowl!) */
    if (a->yawn_cd > 0u) a->yawn_cd--;
    if (a->yawn_ticks > 0u) {
        float u = (float)(26u - a->yawn_ticks) * (1.0f / 26.0f);
        a->yawn_ticks--;
        a->face_rig.mouth_mode = RW_MOUTH_YAWN;
        a->face_rig.mouth_open = rw_sinf(u * RW_PI);
        a->face_rig.lid_top = rw_maxf(a->face_rig.lid_top, 0.48f * a->face_rig.mouth_open);
        if (is_pk) {
            a->face_rig.ant_l = rw_mixf(a->face_rig.ant_l, -0.65f, 0.35f);
            a->face_rig.ant_r = rw_mixf(a->face_rig.ant_r, -0.60f, 0.35f);
        }
    } else if (!is_pk && a->blow_ticks > 0u) {
        /* SpongeBob puckered 'o' blowing shimmering soap bubbles at ticks 24, 15, 6! */
        a->face_rig.mouth_mode = RW_MOUTH_SCOWL; /* SB puckered 'o' */
        a->face_rig.mouth_open = 0.55f + 0.40f * rw_sinf((float)a->blow_ticks * 0.7f);
        if (a->blow_ticks == 24u || a->blow_ticks == 15u || a->blow_ticks == 6u) {
            float dir = (a->face < 0) ? -1.0f : 1.0f;
            float mx = a->x + (a->face < 0 ? -12.0f : 16.0f);
            float my = 146.0f;
            pet_spawn_soap(pt, mx, my, dir * pet_randf(pt, 0.75f, 1.15f), -pet_randf(pt, 0.62f, 0.92f));
        }
        a->blow_ticks--;
    } else if (is_pk && a->whistle_ticks > 0u) {
        /* Plankton caught-peeking innocent whistling 'o'! */
        a->face_rig.mouth_mode = RW_MOUTH_WHISTLE;
        a->face_rig.mouth_open = 0.50f + 0.45f * rw_sinf((float)a->whistle_ticks * 0.55f);
        a->whistle_ticks--;
    } else if (a->mouth_timer > 0u) {
        a->mouth_timer--;
        a->face_rig.mouth_mode = a->mouth_mode;
        a->face_rig.mouth_open = 0.72f + 0.22f * rw_sinf(t_sec * 8.0f);
    } else if (is_pk && a->d_grudge_warm > 0.30f) {
        a->face_rig.mouth_mode = RW_MOUTH_SCOWL;
        a->face_rig.mouth_open = 0.5f;
    } else {
        a->face_rig.mouth_mode = RW_MOUTH_NEUTRAL;
        a->face_rig.mouth_open = 0.0f;
    }
}

/* ---- Helper: Set Baseline Resting Expression from Continuous Drives ---- */

static inline void pet_apply_pk_mood(PetActor *pk, float t_sec) {
    float breathe = 0.22f * rw_sinf(t_sec * 1.6f);
    if (pk->d_grudge_warm > 0.28f) {
        /* 45-second Grudge Memory: visibly brooding V-brow + flattened angry cat-ear antennae! */
        float g = rw_clampf((pk->d_grudge_warm - 0.20f) * 1.25f, 0.0f, 1.0f);
        pk->tgt_brow_tilt = 0.56f + 0.50f * g;
        pk->tgt_brow_lift = -1.35f * g + breathe * 0.3f;
        pk->tgt_brow_asym = 0.18f * g;
        pk->tgt_lid_top   = 0.34f * g;
        pk->tgt_lid_bot   = 0.16f * g;
        pk->tgt_pupil_sc  = 1.0f - 0.09f * g;
        pk->tgt_ant_l     = -0.92f * g;
        pk->tgt_ant_r     = -0.90f * g;
    } else if (pk->d_energy < 0.42f) {
        float s = (0.42f - pk->d_energy) * 2.2f;
        pk->tgt_brow_tilt = 0.38f;
        pk->tgt_brow_lift = -0.3f + breathe;
        pk->tgt_brow_asym = 0.0f;
        pk->tgt_lid_top   = rw_minf(0.28f, 0.14f + 0.18f * s);
        pk->tgt_lid_bot   = 0.04f;
        pk->tgt_pupil_sc  = 0.98f;
        pk->tgt_ant_l     = -0.45f * s;
        pk->tgt_ant_r     = -0.40f * s;
    } else {
        pk->tgt_brow_tilt = 0.54f + 0.08f * rw_sinf(t_sec * 0.9f);
        pk->tgt_brow_lift = breathe;
        pk->tgt_brow_asym = 0.08f * rw_sinf(t_sec * 0.65f);
        pk->tgt_lid_top   = 0.0f;
        pk->tgt_lid_bot   = 0.0f;
        pk->tgt_pupil_sc  = 1.0f;
        pk->tgt_ant_l     = 0.08f * rw_sinf(t_sec * 1.1f);
        pk->tgt_ant_r     = 0.10f * rw_cosf(t_sec * 1.3f);
    }
}

static inline void pet_apply_sb_mood(PetActor *sb, const PetActor *pk, float t_sec) {
    if (pk->d_grudge_warm > 0.55f) {
        /* Gentle sympathetic concern when buddy Plankton is brooding! */
        sb->tgt_lid_top  = 0.16f;
        sb->tgt_lid_bot  = 0.0f;
        sb->tgt_pupil_sc = 0.96f;
    } else if (sb->d_energy < 0.40f) {
        sb->tgt_lid_top  = 0.22f;
        sb->tgt_lid_bot  = 0.04f;
        sb->tgt_pupil_sc = 0.98f;
    } else {
        /* Warm, cheerful SpongeBob eyes with subtle happy smile cheek on gentle rhythm */
        float warm_smile = (sb->d_grudge_warm > 0.72f && rw_sinf(t_sec * 0.7f) > 0.55f) ? 0.20f : 0.0f;
        sb->tgt_lid_top  = 0.0f;
        sb->tgt_lid_bot  = warm_smile;
        sb->tgt_pupil_sc = 1.02f;
    }
}

/* ---- Core 24 FPS Ethological Utility AI + 4-Beat + Live Face Tick ---- */

static inline void pet_step(ReefPet *pt, uint32_t bg_seed, unsigned back,
                            const Aqd6Bubble *bubs, unsigned n_bubs) {
    pt->step_count++;
    const float tm = (float)(back % 1320u) * (1.0f / 24.0f);
    const float t_sec = (float)pt->step_count * (1.0f / 24.0f);
    const float MIN_SEP = 102.0f;

    if (pt->social_cd > 0u) pt->social_cd--;
    if (pt->eco_cd > 0u) pt->eco_cd--;
    if (pt->viewer_cd > 0u) pt->viewer_cd--;
    if (pt->grudge_cooldown > 0u) pt->grudge_cooldown--;
    if (pt->caught_cd > 0u) pt->caught_cd--;
    if (pt->holo_burst_age > 0u) {
        if (++pt->holo_burst_age >= 15u) pt->holo_burst_age = 0u;
    }
    if (pt->pk.sleep_pop_age > 0u) {
        if (++pt->pk.sleep_pop_age >= 10u) pt->pk.sleep_pop_age = 0u;
    }
    if (pt->sb.sleep_pop_age > 0u) {
        if (++pt->sb.sleep_pop_age >= 10u) pt->sb.sleep_pop_age = 0u;
    }
    if (pt->pk.nap_stage == 0u && pt->pk.nap_cd > 0u) pt->pk.nap_cd--;
    if (pt->sb.nap_stage == 0u && pt->sb.nap_cd > 0u) pt->sb.nap_cd--;
    pet_step_thought(pt);

    /* Sample live ecosystem positions at current world time tm (including two-way offsets!) */
    float jx = 0.0f, jy = 0.0f, shx = 0.0f, shy = 0.0f, crx = 0.0f, cry = 0.0f, srx = 0.0f, sry = 0.0f;
    float fsx = 0.0f, fsy = 0.0f;
    float raw_crx = 0.0f;
    const bool has_jelly    = rw_jellyfish_pos(tm, bg_seed, &jx, &jy);
    const bool has_seahorse = rw_seahorse_pos(tm, bg_seed, &shx, &shy);
    const bool has_crab     = rw_hermit_crab_pos_ex(tm, &pt->wfx, &crx, &cry);
    (void)rw_hermit_crab_pos(tm, &raw_crx, NULL);
    const bool has_shrimp   = rw_shrimp_pos_ex(tm, &pt->wfx, &srx, &sry);
    const bool has_school   = rw_fish_school_pos(tm, bg_seed, &fsx, &fsy);

    const bool sb_here    = (pt->sb_presence == SB_HERE);
    const bool sb_visible = (pt->sb_presence != SB_AWAY);

    /* Find closest inviting rising air bubbles for BOTH Plankton & SpongeBob! */
    bool has_bub = false, has_sb_bub = false;
    float bx = 110.0f, by = 140.0f, best_bd = 9999.0f;
    float sbx = 200.0f, sby = 128.0f, best_sbd = 9999.0f;
    const float pk_bub_max = sb_visible ? 182.0f : 242.0f;
    for (unsigned i = 0; i < n_bubs; i++) {
        if (bubs[i].flags & 1u) continue;
        float x = (float)bubs[i].x_q4 * 0.0625f;
        float y = (float)bubs[i].y_q4 * 0.0625f;
        if (x >= 58.0f && x <= pk_bub_max && y >= 82.0f && y <= 206.0f) {
            float d = rw_fabsf(x - pt->pk.x);
            if (d < best_bd) { best_bd = d; bx = x; by = y; has_bub = true; }
        }
        if (sb_here && x >= 134.0f && x <= 254.0f && y >= 68.0f && y <= 206.0f) {
            float d = rw_fabsf(x - pt->sb.x);
            if (d < best_sbd) { best_sbd = d; sbx = x; sby = y; has_sb_bub = true; }
        }
    }

    PetActor *pk = &pt->pk;
    PetActor *sb = &pt->sb;
    pk->vx = 0.0f;
    sb->vx = 0.0f;

    /* =====================================================================
     * 0. AUTONOMOUS GUEST VISIT SCHEDULER (Solo <-> Walk-In <-> Duo <-> Leave)
     * ===================================================================== */
    if (pt->sb_presence == SB_AWAY) {
        if (!pt->feed_active && !pt->tap_active) {
            if (pt->visit_timer > 0u) pt->visit_timer--;
            if (pt->visit_timer == 0u) {
                if (pk->nap_stage > 0u) pet_wake_actor(pt, pk, true, false, 280.0f, 140.0f);
                /* If Plankton is patrolling far right, let him stroll politely toward center-left first! */
                if (pk->x > 136.0f) {
                    if (pk->action != ACT_STROLL || pk->target_x > 122.0f) {
                        pk->action = ACT_STROLL; pk->state = PET_STROLL;
                        pk->beat = BEAT_EXECUTE; pk->beat_age = 0u; pk->beat_dur = 120u;
                        pk->target_x = 104.0f; pk->use_tiptoe = false;
                        pk->clip = PCLIP_NONE; pk->clip_tick = 0u;
                    }
                    pt->visit_timer = 1u;
                } else if (pk->clip == PCLIP_NONE && pk->state != PET_TURN) {
                    pet_start_sb_enter(pt);
                }
            }
        }
    } else if (pt->sb_presence == SB_HERE) {
        if (!pt->feed_active && !pt->tap_active) {
            if (pt->visit_timer > 0u) pt->visit_timer--;
            if (pt->visit_timer <= 24u && sb->nap_stage > 0u) {
                pet_wake_actor(pt, sb, false, false, pk->x, 160.0f);
            }
            if (pt->visit_timer == 0u && sb->action == ACT_REST && sb->clip == PCLIP_NONE &&
                sb->state != PET_TURN && pk->d_grudge_warm < 0.30f) {
                /* Start graceful farewell: wave goodbye -> turn RIGHT -> walk out right! */
                pt->sb_presence = SB_LEAVING;
                pt->sb_leave_stage = 0u;
                pt->stat_sb_leaves++;
                sb->action = ACT_REST;
                sb->state = PET_SOCIAL;
                sb->state_age = 0u;
                sb->beat = BEAT_EXECUTE;
                sb->attn_mode = ATTN_PARTNER;
                sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.34f;
                if (sb->face > 0) {
                    pet_request_face(sb, -1, PET_SOCIAL, pt);
                } else {
                    sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
                    pet_emit_thought(pt, RW_TH_SB_HEART, 34u, 0u, 0u, true);
                }
                if (pk->action == ACT_REST && pk->clip == PCLIP_NONE) {
                    pk->attn_mode = ATTN_PARTNER;
                    if (pk->face < 0) pet_request_face(pk, 1, PET_DRIFT, pt);
                    else { pk->clip = PCLIP_BOW; pk->clip_tick = 0u; }
                }
            }
        }
    }

    /* Update continuous drives & slow habituation recovery (Blumberg 1996) */

    /* =====================================================================
     * 0B. 1.4.7 SPONGEBOB BUBBLE-WAND DETACHMENT & INTERACTIVE SOAP BUBBLES
     * ===================================================================== */
    if (sb->blow_cd > 0u) sb->blow_cd--;
    if (sb_here && sb->clip == SCLIP_BLOW && sb->state != PET_TURN) {
        const float fdir  = (sb->face > 0) ? 1.0f : -1.0f;
        const float sym_x = sb->x + 2.19f;
        if (sb->clip_tick == 12u) {
            /* Puff 1 detaches cleanly from the bubble-wand loop!
             * If Plankton is napping to the left, blow a gentle horizontal breeze bubble toward his nose! */
            float p1_vy = (pk->nap_stage == 2u && fdir < 0.0f)
                        ? -pet_randf(pt, 0.04f, 0.14f)
                        : -pet_randf(pt, 0.45f, 0.72f);
            pet_spawn_soap_ex(pt, sym_x + fdir * 54.0f, 150.8f,
                              fdir * pet_randf(pt, 0.96f, 1.30f), p1_vy,
                              3.2f, 3.9f, 0u);
        } else if (sb->clip_tick == 20u) {
            /* Puff 2 Finale Bubble (Giant Wobbling Rainbow Bubble or Floating Heart Bubble!) */
            uint8_t knd = (sb->blow_style == 2u) ? 2u : 1u;
            pet_spawn_soap_ex(pt, sym_x + fdir * 55.2f, 150.4f,
                              fdir * pet_randf(pt, 0.82f, 1.16f), -pet_randf(pt, 0.38f, 0.62f),
                              4.2f, (knd == 1u) ? 5.6f : 4.6f, knd);
        } else if (sb->clip_tick == 22u) {
            /* Playful trailing mini-bubble! */
            pet_spawn_soap_ex(pt, sym_x + fdir * 52.8f, 152.0f,
                              fdir * pet_randf(pt, 0.68f, 0.98f), -pet_randf(pt, 0.62f, 0.88f),
                              2.0f, 2.7f, 0u);
        }
        /* Plankton watches SpongeBob's bubble wand with fascinated curiosity! */
        if (pk->action == ACT_REST && pk->clip == PCLIP_NONE && pk->d_grudge_warm < 0.45f) {
            pk->attn_mode = ATTN_WORLD;
            pk->attn_x = sym_x + fdir * 52.0f;
            pk->attn_y = 146.0f;
        }
    }

    bool has_soap = false;
    float soap_x = 150.0f, soap_y = 130.0f;
    for (int i = 0; i < 6; i++) {
        PetSoapBubble *b = &pt->soap[i];
        if (!b->active) continue;
        if (b->pop_age > 0u) {
            if (++b->pop_age >= 10u) b->active = false;
            continue;
        }
        b->age++;
        float fvx = rw_water_velocity(bg_seed, tm, b->x, b->y);
        b->vx *= 0.986f;
        b->x = rw_clampf(b->x + b->vx + fvx * 0.016f + 0.18f * rw_sinf(t_sec * 4.5f + (float)i * 1.9f), 22.0f, 278.0f);
        b->y += b->vy;
        float r_cap = (b->r_max > 1.0f) ? b->r_max : 3.9f;
        if (b->r < r_cap) b->r = rw_minf(r_cap, b->r + 0.045f);
        /* 1.4.8 Dir B Causal Wake-Up: Drifting soap bubble touches napping Plankton's snot-bubble -> POP! */
        if (pk->nap_stage == 2u && b->age >= 10u) {
            float pnx = (pk->x - 0.4f) + ((pk->face > 0) ? 22.0f : -22.0f);
            if ((rw_fabsf(b->x - pnx) < 22.0f || rw_fabsf(b->x - pk->x) < 22.0f) &&
                b->y >= 122.0f && b->y <= 188.0f) {
                b->pop_age = 1u;
                pet_wake_actor(pt, pk, true, true, b->x, b->y);
                continue;
            }
        }
        if (sb_here && sb->nap_stage == 2u && b->age >= 10u) {
            float snx = (sb->x + 2.19f) + ((sb->face > 0) ? 38.0f : -38.0f);
            if (rw_fabsf(b->x - snx) < 22.0f && b->y >= 118.0f && b->y <= 168.0f) {
                b->pop_age = 1u;
                pet_wake_actor(pt, sb, false, true, b->x, b->y);
                continue;
            }
        }
        /* Plankton chases & playfully pops soap bubbles drifting near him! */
        if (!pt->feed_active && !pt->tap_active && pk->nap_stage == 0u &&
            rw_fabsf(b->x - pk->x) < 46.0f && b->y > 102.0f && b->y < 176.0f) {
            pk->tgt_ant_l = 0.95f; pk->tgt_ant_r = 0.95f;
            if (pk->action == ACT_REST && pk->clip == PCLIP_NONE && pk->state != PET_TURN) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = b->x; pk->attn_y = b->y;
                float bdx = b->x - pk->x;
                if (b->age >= 14u && rw_fabsf(bdx) <= 27.0f) {
                    pk->clip = PCLIP_REACH; pk->clip_tick = 0u;
                    b->pop_age = 1u; /* Crisp sparkle pop! */
                    if (b->kind == 2u) {
                        /* Popping SpongeBob's Heart Bubble melts Plankton's grudge & makes him blush! */
                        pk->d_grudge_warm *= 0.35f;
                        pet_emit_thought(pt, RW_TH_PK_HEART, 28u, 0u, 0u, true);
                        if (sb_here && sb->action == ACT_REST && sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                            sb->clip = SCLIP_APPLAUSE; sb->clip_tick = 0u;
                        }
                    } else {
                        pet_set_mouth(pk, RW_MOUTH_SMUG, 28u);
                    }
                    pt->stat_fidgets++;
                    continue;
                } else if (rw_fabsf(bdx) > 27.0f && b->y > 122.0f) {
                    /* Tiptoe eagerly toward the drifting soap bubble to catch it! */
                    int8_t dir = (bdx > 0.0f) ? 1 : -1;
                    float pk_lim = sb_visible ? rw_minf(144.0f, sb->x - MIN_SEP) : 228.0f;
                    if ((dir < 0 && pk->x > 56.0f) || (dir > 0 && pk->x < pk_lim)) {
                        if (pk->face != dir) pet_request_face(pk, dir, PET_DRIFT, pt);
                        else {
                            pk->use_tiptoe = true;
                            pet_drive_walk(pk, dir, 0.92f, rw_fabsf(bdx) - 18.0f, true, true);
                        }
                    }
                }
            }
        }
        if (b->y <= 24.5f || b->age >= 128u) {
            b->pop_age = 1u;
        } else if (!has_soap) {
            has_soap = true; soap_x = b->x; soap_y = b->y;
        }
    }

    /* =====================================================================
     * 0C. CAUGHT-PEEKING MICRO-BANTER (PK sneaks peek -> SB catches -> PK whistles!)
     * ===================================================================== */
    if (pt->caught_stage > 0u) {
        if (!sb_here || pt->feed_active || pt->tap_active || pk->d_grudge_warm > 0.30f) {
            pt->caught_stage = 0u;
        } else if (pt->caught_stage == 1u) {
            /* Plankton sneaks a sly sideways glance at SpongeBob! */
            pk->attn_mode = ATTN_SIDE_EYE;
            pk->tgt_brow_asym = 0.85f; pk->tgt_brow_tilt = 0.40f;
            pk->tgt_ant_l = 0.65f; pk->tgt_ant_r = -0.35f;
            if (++pt->caught_timer >= 18u) {
                /* SpongeBob catches Plankton looking & beams with a big laugh + wave! */
                pt->caught_stage = 2u;
                pt->caught_timer = 0u;
                sb->attn_mode = ATTN_PARTNER;
                sb->tgt_lid_bot = 0.36f;
                pet_set_mouth(sb, RW_MOUTH_WHISTLE, 32u); /* Wide happy laugh! */
                if (sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                    if (sb->face > 0) {
                        pet_request_face(sb, -1, PET_DRIFT, pt);
                    } else {
                        sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
                    }
                }
                /* Plankton's antennae shoot up in split-second bust -> looks away whistling innocently! */
                pk->ant_tw_l = 0.95f; pk->ant_tw_r = 0.95f;
                pk->tgt_ant_l = 0.78f; pk->tgt_ant_r = -0.25f;
                pk->attn_mode = ATTN_WORLD;
                pk->attn_x = pk->x - (float)pk->face * 70.0f;
                pk->attn_y = 65.0f;
                pk->whistle_ticks = 30u;
                pet_trigger_blink(pk, true, pt);
                pet_emit_thought(pt, RW_TH_PK_NOTE, 28u, 0u, 0u, true);
            }
        } else {
            pk->attn_mode = ATTN_WORLD;
            pk->attn_x = pk->x - (float)pk->face * 70.0f;
            pk->attn_y = 65.0f;
            sb->attn_mode = ATTN_PARTNER;
            if (pt->caught_timer == 7u && sb->clip == PCLIP_NONE && sb->face < 0 && sb->state != PET_TURN) {
                sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
            }
            if (++pt->caught_timer >= 28u) {
                if (pk->clip == PCLIP_NONE) {
                    pk->clip = PCLIP_SHY; pk->clip_tick = 0u;
                }
                pt->caught_stage = 0u;
                pt->caught_cd = 260u;
            }
        }
    }
    pk->d_curiosity   = rw_clampf(pk->d_curiosity   + (has_jelly ? 0.0036f : 0.0018f), 0.0f, 1.0f);
    pk->d_scheme_soc  = rw_clampf(pk->d_scheme_soc  + 0.0020f, 0.0f, 1.0f);
    pk->d_grudge_warm = rw_clampf(pk->d_grudge_warm - (pt->bgm_on ? 0.00175f : 0.00085f), 0.0f, 1.0f);
    pk->d_energy      = rw_clampf(pk->d_energy + (pk->action == ACT_REST ? 0.0028f : -0.0016f),
                                  pt->bgm_on ? 0.58f : 0.22f, 1.0f);

    sb->d_curiosity   = rw_clampf(sb->d_curiosity   + (has_jelly ? 0.0032f : 0.0015f), 0.0f, 1.0f);
    sb->d_scheme_soc  = rw_clampf(sb->d_scheme_soc  + 0.0019f, 0.0f, 1.0f);
    sb->d_grudge_warm = rw_clampf(sb->d_grudge_warm + (pk->d_grudge_warm > 0.3f ? -0.0003f : 0.0006f), 0.35f, 1.0f);
    sb->d_energy      = rw_clampf(sb->d_energy + (sb->action == ACT_REST ? 0.0026f : -0.0014f),
                                  pt->bgm_on ? 0.62f : 0.25f, 1.0f);

    /* 0D. 1.4.5 BGM MUSICAL GROOVE CADENCE (Whistling, Singing, Beat-Clapping & Duo Jam!) */
    if (pt->bgm_on && !pt->feed_active && !pt->tap_active && pt->caught_stage == 0u) {
        if (pk->yawn_cd < 48u) pk->yawn_cd = 48u;
        if (sb->yawn_cd < 48u) sb->yawn_cd = 48u;
        if (pt->bgm_note_cd > 0u) pt->bgm_note_cd--;
        if (pt->bgm_note_cd == 0u) {
            pt->bgm_note_cd = (uint16_t)pet_range(pt, 72, 124);
            pt->stat_bgm_grooves++;
            if (sb_here) {
                int jam = pet_range(pt, 0, 2);
                if (jam == 0 && pk->action == ACT_REST && pk->clip == PCLIP_NONE && pk->state != PET_TURN &&
                    pk->d_grudge_warm < 0.28f && sb->action == ACT_REST && sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                    /* Synchronized Duo Jam: Plankton poses/bows proudly while SpongeBob claps or cheers! */
                    pk->attn_mode = ATTN_PARTNER;
                    sb->attn_mode = ATTN_PARTNER;
                    pk->clip = (pet_range(pt, 0, 1) == 0) ? PCLIP_PROUD : PCLIP_BOW;
                    pk->clip_tick = 0u;
                    sb->clip = (pet_range(pt, 0, 2) == 0) ? SCLIP_CHEER : SCLIP_APPLAUSE;
                    sb->clip_tick = 0u;
                    pet_emit_thought(pt, RW_TH_SB_NOTE, 32u, 0u, 0u, false);
                } else if (jam == 1 && pk->action == ACT_REST && pk->yawn_ticks == 0u && pk->d_grudge_warm < 0.30f) {
                    /* Plankton whistles & looks happily up at his floating musical note! */
                    pk->whistle_ticks = 30u;
                    pk->attn_mode = ATTN_WORLD;
                    pk->attn_x = pk->x + (float)pk->face * 24.0f;
                    pk->attn_y = 64.0f;
                    if (pk->clip == PCLIP_NONE && pk->state != PET_TURN && pet_range(pt, 0, 2) == 0) {
                        pk->clip = PCLIP_BOW;
                        pk->clip_tick = 0u;
                    }
                    pet_emit_thought(pt, RW_TH_PK_NOTE, 28u, 0u, 0u, false);
                } else if (sb->action == ACT_REST && sb->clip == PCLIP_NONE && sb->state != PET_TURN && sb->blow_ticks == 0u) {
                    /* SpongeBob sings / bobs his head / claps on the beat! */
                    sb->clip = (pet_range(pt, 0, 1) == 0) ? SCLIP_NOD : SCLIP_APPLAUSE;
                    sb->clip_tick = 0u;
                    pet_set_mouth(sb, RW_MOUTH_WHISTLE, 28u);
                    pet_emit_thought(pt, RW_TH_SB_NOTE, 28u, 0u, 0u, false);
                }
            } else if (pt->sb_presence == SB_AWAY && pk->action == ACT_REST && pk->yawn_ticks == 0u) {
                /* Solo Plankton whistling & grooving happily to the radio! */
                pk->whistle_ticks = 28u;
                pk->attn_mode = ATTN_WORLD;
                pk->attn_x = pk->x + (float)pk->face * 26.0f;
                pk->attn_y = 64.0f;
                if (pk->clip == PCLIP_NONE && pk->state != PET_TURN && pet_range(pt, 0, 1) == 0) {
                    pk->clip = (pet_range(pt, 0, 1) == 0) ? PCLIP_PROUD : PCLIP_BOW;
                    pk->clip_tick = 0u;
                }
                pet_emit_thought(pt, RW_TH_PK_NOTE, 28u, 0u, 0u, false);
            }
        }
    }

    for (int i = 0; i < ACT_COUNT; i++) {
        pk->hab[i] = rw_maxf(0.0f, pk->hab[i] - 0.00080f);
        sb->hab[i] = rw_maxf(0.0f, sb->hab[i] - 0.00080f);
    }

    /* =====================================================================
     * 0E. 1.4.6 TWO-WAY CAUSAL ECOLOGY & INTERACTIVE LANDMARK PHYSICS
     * ===================================================================== */
    RwWorldFx *wfx = &pt->wfx;
    if (wfx->crab_cd > 0u)     wfx->crab_cd--;
    if (wfx->shrimp_cd > 0u)   wfx->shrimp_cd--;
    if (wfx->jelly_cd > 0u)    wfx->jelly_cd--;
    if (wfx->seahorse_cd > 0u) wfx->seahorse_cd--;
    if (wfx->school_cd > 0u)   wfx->school_cd--;
    if (wfx->shell_cd > 0u)    wfx->shell_cd--;
    if (wfx->spore_cd_l > 0u)  wfx->spore_cd_l--;
    if (wfx->spore_cd_r > 0u)  wfx->spore_cd_r--;

    /* 1) Awakened Left Pink Scallop Shell fountain & glowing bioluminescent spores */
    if (wfx->shell_burst_age > 0u) {
        if (wfx->shell_burst_age == 2u) {
            if (pk->nap_stage > 0u) pet_wake_actor(pt, pk, true, true, 86.0f, 180.0f);
            if (sb_here && sb->nap_stage > 0u) pet_wake_actor(pt, sb, false, true, 86.0f, 160.0f);
        }
        if (++wfx->shell_burst_age > 80u) wfx->shell_burst_age = 0u;
    }
    bool has_spore = false;
    float sp_x = 150.0f, sp_y = 140.0f;
    for (int i = 0; i < RW_MAX_SPORES; i++) {
        RwSpore *sp = &wfx->spores[i];
        if (!sp->active) continue;
        sp->age++;
        float fvx = rw_water_velocity(bg_seed, tm, sp->x, sp->y);
        sp->vx *= 0.96f;
        sp->x = rw_clampf(sp->x + sp->vx + fvx * 0.022f + 0.16f * rw_sinf(t_sec * 3.8f + (float)i * 1.5f),
                          18.0f, 282.0f);
        sp->y += sp->vy;
        if (sp->age >= sp->life || sp->y <= 26.0f) {
            sp->active = false;
        } else if (!has_spore) {
            has_spore = true; sp_x = sp->x; sp_y = sp->y;
        }
    }

    /* 2) Moon Jellyfish, Mini Seahorse & Distant Fish School two-way resonance */
    if (wfx->jelly_glow_age > 0u) {
        if (++wfx->jelly_glow_age > 38u) wfx->jelly_glow_age = 0u;
    } else if (has_jelly && (wfx->jelly_cd == 0u || (sb_here && sb->clip == SCLIP_JELLY && sb->clip_tick == 16u))) {
        bool pk_res = (pk->clip == PCLIP_LOOKUP || pk->clip == PCLIP_REACH) &&
                      pk->clip_tick == 12u && rw_fabsf(pk->x - jx) < 58.0f;
        bool sb_net = sb_here && sb->clip == SCLIP_JELLY && sb->clip_tick == 16u;
        bool sb_res = sb_net || (sb_here && (sb->clip == SCLIP_CHEER || sb->clip == SCLIP_APPLAUSE || sb->clip == SCLIP_INVITE) &&
                      sb->clip_tick == 14u && rw_fabsf(sb->x - jx) < 70.0f);
        if (pk_res || sb_res) {
            wfx->jelly_glow_age = 1u;
            wfx->jelly_cd = 110u;
            pt->stat_world_events++;
        }
    }
    if (wfx->seahorse_glow_age > 0u) {
        if (++wfx->seahorse_glow_age > 32u) wfx->seahorse_glow_age = 0u;
    } else if (has_seahorse && wfx->seahorse_cd == 0u) {
        bool pk_res = (pk->clip == PCLIP_LOOKUP || pk->clip == PCLIP_PEER || pk->clip == PCLIP_REACH) &&
                      pk->clip_tick == 10u && rw_fabsf(pk->x - shx) < 48.0f;
        bool sb_res = sb_here && sb->action == ACT_ECO_GAZE && sb->eco_kind == 3u &&
                      sb->clip != PCLIP_NONE && sb->clip_tick == 10u;
        if (pk_res || sb_res) {
            wfx->seahorse_glow_age = 1u;
            wfx->seahorse_cd = 110u;
            pt->stat_world_events++;
        }
    }
    if (wfx->school_scatter_age > 0u) {
        if (++wfx->school_scatter_age > 24u) wfx->school_scatter_age = 0u;
    } else if (has_school && wfx->school_cd == 0u) {
        if ((pt->tap_active && pt->tap_age == 2u) ||
            (sb_here && (sb->clip == SCLIP_CHEER || sb->clip == SCLIP_JELLY) && sb->clip_tick == 18u)) {
            wfx->school_scatter_age = 1u;
            wfx->school_cd = 90u;
            pt->stat_world_events++;
        }
    }

    /* 3) Pink-Shelled Hermit Crab: Startled Shell-Tuck -> Eye-Stalk Periscope -> Friendly Pincer Wave! */
    if (!has_crab) {
        wfx->crab_state = 0u;
        wfx->crab_age = 0u;
        wfx->crab_x_off = 0.0f;
    } else if (wfx->crab_state == 1u) {
        wfx->crab_x_off = rw_clampf(wfx->crab_anchor_x - raw_crx, -26.0f, 26.0f);
        if (++wfx->crab_age > 22u) {
            wfx->crab_state = 2u;
            wfx->crab_age = 1u;
        }
    } else if (wfx->crab_state == 2u) {
        wfx->crab_x_off = rw_clampf(wfx->crab_anchor_x - raw_crx, -26.0f, 26.0f);
        if (wfx->crab_age == 14u) {
            /* Crab waves its little pincer hello -> nearby character warmly responds! */
            if (rw_fabsf(pk->x - crx) < 44.0f && pk->clip == PCLIP_NONE && pk->state != PET_TURN && !pt->feed_active) {
                pk->clip = PCLIP_BOW; pk->clip_tick = 0u;
                pet_emit_thought(pt, RW_TH_PK_HEART, 26u, 0u, 0u, false);
            }
            if (sb_here && rw_fabsf(sb->x - crx) < 44.0f && !pt->feed_active) {
                sb->tgt_lid_bot = 0.34f;
                if (sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                    sb->clip = SCLIP_APPLAUSE; sb->clip_tick = 0u;
                }
            }
        }
        if (++wfx->crab_age > 34u) {
            wfx->crab_state = 0u;
            wfx->crab_age = 0u;
        }
    } else {
        wfx->crab_x_off *= 0.96f;
        if (wfx->crab_cd == 0u) {
            bool pk_near = (rw_fabsf(pk->x - crx) < 34.0f) &&
                           (pk->clip == PCLIP_PEER || pk->clip == PCLIP_REACH ||
                            (pk->action == ACT_ECO_GAZE && pk->eco_kind == 4u));
            bool sb_near = sb_here && (rw_fabsf(sb->x - crx) < 32.0f) &&
                           (sb->clip == SCLIP_PUZZLED || sb->clip == SCLIP_EXPLAIN || sb->clip == SCLIP_APPLAUSE ||
                            (sb->action == ACT_ECO_GAZE && sb->eco_kind == 4u && sb->beat == BEAT_EXECUTE));
            if (pk_near || sb_near) {
                wfx->crab_state = 1u;
                wfx->crab_age = 1u;
                wfx->crab_anchor_x = crx;
                wfx->crab_cd = 140u;
                pt->stat_world_events++;
            }
        }
    }

    /* 4) Scuttling Seabed Shrimp: Sand-Kick Dart-Leap & Hilarious Reverse Startle on Plankton! */
    if (!has_shrimp) {
        wfx->shrimp_hop_age = 0u;
        wfx->shrimp_x_off = 0.0f;
    } else if (wfx->shrimp_hop_age > 0u) {
        if (wfx->shrimp_hop_age <= 14u) {
            wfx->shrimp_x_off = rw_clampf(wfx->shrimp_x_off + (float)wfx->shrimp_dart_dir * 1.15f, -28.0f, 28.0f);
        }
        if (++wfx->shrimp_hop_age > 22u) wfx->shrimp_hop_age = 0u;
    } else if (wfx->shrimp_cd == 0u) {
        bool pk_trig = (rw_fabsf(pk->x - srx) < 23.0f) ||
                       (pk->action == ACT_ECO_GAZE && pk->eco_kind == 5u && rw_fabsf(pk->x - srx) < 36.0f &&
                        (pk->clip == PCLIP_PEER || pk->clip == PCLIP_REACH));
        bool sb_trig = sb_here && ((rw_fabsf(sb->x - srx) < 22.0f) ||
                       (sb->action == ACT_ECO_GAZE && sb->eco_kind == 5u && rw_fabsf(sb->x - srx) < 36.0f &&
                        sb->clip != PCLIP_NONE));
        if (pk_trig || sb_trig) {
            float ax = pk_trig ? pk->x : sb->x;
            wfx->shrimp_dart_dir = (srx >= ax) ? 1 : -1;
            wfx->shrimp_launch_x = srx;
            wfx->shrimp_launch_y = sry;
            wfx->shrimp_hop_age = 1u;
            wfx->shrimp_cd = 110u;
            pt->stat_world_events++;
            /* Jumping shrimp pops any sleeping snot-bubble right near the sleeper's feet! */
            if (pk_trig && pk->nap_stage > 0u) {
                pet_wake_actor(pt, pk, true, true, srx, sry - 12.0f);
            } else if (sb_trig && sb->nap_stage > 0u) {
                pet_wake_actor(pt, sb, false, true, srx, sry - 12.0f);
            } else if (pk_trig && rw_fabsf(pk->x - srx) < 25.0f && !pt->feed_active && !pt->tap_active &&
                pk->state != PET_TURN && pk->clip != PCLIP_STARTLE) {
                pk->clip = PCLIP_STARTLE;
                pk->clip_tick = 0u;
                pk->attn_mode = ATTN_WORLD;
                pk->attn_x = srx;
                pk->attn_y = sry - 12.0f;
                pet_emit_thought(pt, RW_TH_PK_EXCLAIM, 24u, 0u, 0u, true);
                if (sb_here && sb->action == ACT_REST && sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                    sb->attn_mode = ATTN_PARTNER;
                    sb->tgt_lid_bot = 0.36f;
                    pet_set_mouth(sb, RW_MOUTH_WHISTLE, 28u);
                    sb->clip = SCLIP_APPLAUSE;
                    sb->clip_tick = 0u;
                }
            }
        }
    }

    /* =====================================================================
     * 1. LIVE PHYSICS FEEDING (Grounded trot + continuous pellet eye-tracking!)
     * ===================================================================== */
    if (pt->feed_active) {
        pt->feed_age++;
        int alive = 0;
        float aim_x = pk->target_x, aim_y = 90.0f;
        float sb_aim_x = sb->x, sb_aim_y = 80.0f;
        bool has_p = false, close_y = false;
        for (int i = 0; i < 3; i++) {
            PetPellet *pl = &pt->pellets[i];
            if (pt->feed_age == pl->spawn_tick) pl->active = true;
            if (pl->active && !pl->caught) {
                alive++;
                float fvx = rw_water_velocity(bg_seed, tm, pl->x, pl->y);
                pl->x = rw_clampf(pl->x + fvx * 0.018f + 0.22f * rw_sinf(t_sec * 3.5f + (float)i * 2.0f), 58.0f, 242.0f);
                pl->y += pl->vy;
                if (!pl->for_sb && !has_p) {
                    aim_x = pl->x; aim_y = pl->y;
                    has_p = true;
                    if (pl->y >= 132.0f) close_y = true;
                }
                if (pl->for_sb) { sb_aim_x = pl->x; sb_aim_y = pl->y; }
                if (!pl->for_sb && pl->y >= 186.0f) {
                    pl->caught = true; pl->pop_age = 1u;
                } else if (pl->for_sb && pl->y >= 170.0f) {
                    pl->caught = true; pl->pop_age = 1u;
                }
            } else if (pl->pop_age > 0u && pl->pop_age < 15u) {
                pl->pop_age++;
                alive++;
            }
        }
        pk->attn_mode = ATTN_WORLD; pk->attn_x = aim_x; pk->attn_y = aim_y;
        sb->attn_mode = ATTN_WORLD; sb->attn_x = sb_aim_x; sb->attn_y = sb_aim_y;

        if (pt->feed_age >= 32u && has_p && pk->clip == PCLIP_NONE) {
            float pk_feed_hi = (pt->sb_presence == SB_HERE) ? (sb->x - MIN_SEP) : 142.0f;
            float dest = rw_clampf(aim_x - 10.0f, 56.0f, pk_feed_hi);
            float dx = dest - pk->x;
            if (rw_fabsf(dx) > 3.0f && !close_y) {
                int8_t dir = (dx > 0.0f) ? 1 : -1;
                if (pk->face != dir) {
                    pet_request_face(pk, dir, PET_FEED_CHASE, pt);
                } else {
                    pet_drive_walk(pk, dir, 1.28f, rw_fabsf(dx), true, true);
                }
            } else if (close_y) {
                if (pk->face < 0) pet_request_face(pk, 1, PET_FEED_CHASE, pt);
                else { pk->clip = PCLIP_REACH; pk->clip_tick = 0u; }
            }
        } else if (!has_p && pt->feed_age >= 98u && pt->feed_age < 136u && pk->clip == PCLIP_NONE) {
            pk->clip = PCLIP_BOW; pk->clip_tick = 0u;
        }
        if (pt->sb_presence == SB_HERE) {
            if (pt->feed_age == 34u && sb->state == PET_FEED_CHASE && sb->clip == PCLIP_NONE) {
                sb->clip = SCLIP_CHEER; sb->clip_tick = 0u;
            } else if (pt->feed_age == 94u && sb->state == PET_FEED_CHASE && sb->clip == PCLIP_NONE) {
                sb->clip = SCLIP_APPLAUSE; sb->clip_tick = 0u;
                pet_emit_thought(pt, RW_TH_BOTH_HEART, 42u, 0u, 0u, true);
            } else if (pt->feed_age >= 122u) {
                sb->attn_mode = ATTN_PARTNER;
                sb->tgt_lid_bot = 0.34f;
                pk->tgt_brow_lift = 0.6f; pk->tgt_brow_tilt = 0.35f; pk->tgt_lid_bot = 0.16f;
            }
        } else if (pt->feed_age == 94u) {
            pet_emit_thought(pt, RW_TH_PK_HEART, 36u, 0u, 0u, true);
        }
        if (pt->feed_age >= 172u && alive == 0) {
            pt->feed_active = false;
            pk->state = PET_DRIFT; pk->action = ACT_REST; pk->beat = BEAT_EXECUTE; pk->state_timer = 72u;
            if (pt->sb_presence == SB_HERE) {
                sb->state = PET_DRIFT; sb->action = ACT_REST; sb->beat = BEAT_EXECUTE; sb->state_timer = 68u;
            }
            if (pt->affinity < 4) pt->affinity++;
            sb->d_grudge_warm = rw_minf(1.0f, sb->d_grudge_warm + 0.25f);
        }
    }

    /* =====================================================================
     * 2. LIVE TAP-GLASS LIFECYCLE (Startle -> Curious Eye-Lock -> Viewer Glance!)
     * ===================================================================== */
    if (pt->tap_active) {
        pt->tap_age++;
        if (pt->tap_age == 28u) {
            int8_t p_want = ((float)pt->tap_x >= pk->x) ? 1 : -1;
            if (pk->face != p_want) pet_request_face(pk, p_want, PET_TAP_REACT, pt);
            if (pt->sb_presence == SB_HERE) {
                int8_t s_want = ((float)pt->tap_x >= sb->x) ? 1 : -1;
                if (sb->face != s_want) pet_request_face(sb, s_want, PET_TAP_REACT, pt);
            }
            pet_emit_thought(pt, RW_TH_PK_QUESTION, 24u, 0u, 0u, true);
        } else if (pt->tap_age == 40u) {
            pk->attn_mode = ATTN_VIEWER;
            pk->tgt_brow_asym = 0.75f; pk->tgt_brow_tilt = 0.45f; pk->tgt_brow_lift = 0.9f;
            if (pt->sb_presence == SB_HERE) {
                sb->attn_mode = ATTN_VIEWER;
                sb->tgt_lid_bot = 0.20f;
            }
            pet_trigger_blink(pk, false, pt);
        }
        if (pt->tap_age >= 64u) {
            pt->tap_active = false;
            pk->state = PET_DRIFT; pk->action = ACT_REST; pk->beat = BEAT_EXECUTE; pk->state_timer = 58u;
            if (pt->sb_presence == SB_HERE) {
                sb->state = PET_DRIFT; sb->action = ACT_REST; sb->beat = BEAT_EXECUTE; sb->state_timer = 60u;
            }
        }
    }

    /* =====================================================================
     * 3. PLANKTON ETHOLOGICAL UTILITY AI + 4-BEAT NARRATIVE CONTROLLER
     * ===================================================================== */
    pk->state_age++;
    pk->beat_age++;
    if (pk->state == PET_TURN) {
        if (++pk->clip_tick >= pet_pk_clip_len(pk->clip)) {
            pk->face = pk->want_face;
            pk->clip = PCLIP_NONE;
            pk->clip_tick = 0u;
            pk->state = pk->next_state;
            pk->state_age = 0u;
        }
    } else if (!pt->feed_active && !pt->tap_active && pk->nap_stage > 0u) {
        /* 1.4.8 Dir B: Plankton Cozy Corner Nap (Drowsy Settle -> Breathing Snot-Bubble + zZ -> Wake) */
        pk->vx = 0.0f;
        pk->nap_age++;
        pk->d_energy = rw_clampf(pk->d_energy + 0.0065f, 0.0f, 1.0f);
        if (pk->nap_stage == 1u) {
            pk->tgt_lid_top = 0.65f;
            if (pk->nap_age >= 18u) {
                pk->nap_stage = 2u;
                pk->nap_age = 0u;
            }
        } else {
            pk->tgt_lid_top = 0.95f;
            if (pk->nap_age >= pk->nap_dur) {
                pet_wake_actor(pt, pk, true, false, pk->x + (float)pk->face * 30.0f, 150.0f);
            }
        }
    } else if (!pt->feed_active && !pt->tap_active) {
        const float pk_hi = (pt->sb_presence == SB_AWAY) ? 228.0f : rw_minf(144.0f, sb->x - MIN_SEP);

        /* --- A. Lively Micro-Fidget Living Presence (ACT_REST) --- */
        if (pk->action == ACT_REST) {
            pet_apply_pk_mood(pk, t_sec);
            /* Continuous alive ambient gaze even while resting! */
            if (pt->caught_stage > 0u) {
                /* Caught-peeking banter owns gaze briefly */
            } else if (pt->sb_presence == SB_ENTERING || pt->sb_presence == SB_LEAVING) {
                pk->attn_mode = ATTN_PARTNER;
                pk->tgt_ant_l = 0.72f; pk->tgt_ant_r = 0.75f;
                if (pk->face < 0 && pk->clip == PCLIP_NONE && sb->x > pk->x + 20.0f) {
                    pet_request_face(pk, 1, PET_DRIFT, pt);
                }
            } else if (sb_here && pk->d_grudge_warm > 0.30f) {
                if ((pt->step_count % 96u) < 58u) {
                    pk->attn_mode = ATTN_SIDE_EYE;
                } else {
                    pk->attn_mode = ATTN_WORLD;
                    pk->attn_x = pk->x + (float)pk->face * 48.0f;
                    pk->attn_y = 174.0f;
                }
            } else if (has_soap) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = soap_x; pk->attn_y = soap_y;
                pk->tgt_ant_l = 0.65f; pk->tgt_ant_r = 0.70f;
            } else if (wfx->shell_burst_age > 0u && wfx->shell_burst_age < 66u) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = 86.0f; pk->attn_y = 82.0f;
            } else if (has_spore) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = sp_x; pk->attn_y = sp_y;
            } else if (has_jelly && (pt->step_count % 72u) < 42u) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = jx; pk->attn_y = jy;
            } else if (has_seahorse && (pt->step_count % 84u) < 38u) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = shx; pk->attn_y = shy;
            } else if (has_bub && (pt->step_count % 60u) < 28u) {
                pk->attn_mode = ATTN_WORLD; pk->attn_x = bx; pk->attn_y = by;
            } else if (sb_here) {
                pk->attn_mode = ATTN_PARTNER;
            } else {
                pk->attn_mode = ATTN_WORLD;
                pk->attn_x = 150.0f + 95.0f * rw_sinf(t_sec * 0.45f);
                pk->attn_y = 148.0f + 22.0f * rw_cosf(t_sec * 0.65f);
            }

            /* High-Frequency Plankton Micro-Fidgets (every 0.9..2.0s while standing!) */
            if (pk->fidget_cd > 0u) pk->fidget_cd--;
            if (pk->fidget_cd == 0u && pk->clip == PCLIP_NONE && pk->state != PET_TURN &&
                pk->yawn_ticks == 0u && pk->whistle_ticks == 0u && pt->caught_stage == 0u &&
                pt->sb_presence != SB_ENTERING && pt->sb_presence != SB_LEAVING) {
                uint8_t fg = (uint8_t)pet_range(pt, 0, 4);
                if (fg == pk->last_fidget) fg = (uint8_t)((fg + 1u) % 5u);
                pk->last_fidget = fg;
                pk->fidget_cd = (uint16_t)pet_range(pt, 24, 48);
                pt->stat_fidgets++;
                if (fg == 0u && sb_here && pt->caught_cd == 0u && pk->d_grudge_warm < 0.25f &&
                    sb->action == ACT_REST && sb->clip == PCLIP_NONE) {
                    /* Trigger hilarious Caught-Peeking Banter! */
                    pt->caught_stage = 1u; pt->caught_timer = 0u;
                    pt->stat_caught_peeks++;
                    pet_set_mouth(pk, RW_MOUTH_SMUG, 20u);
                } else if (fg == 1u) {
                    /* Lively short hand-drawn body micro-gesture (bidirectional in 1.4.5!) */
                    int sub = pet_range(pt, 0, 3);
                    if (sub == 0) pk->clip = PCLIP_PEER;
                    else if (sub == 1) pk->clip = PCLIP_SCAN;
                    else if (sub == 2) pk->clip = PCLIP_PROUD;
                    else pk->clip = PCLIP_LOOKUP;
                    pk->clip_tick = 0u;
                } else if (fg == 2u && pk->d_grudge_warm < 0.30f) {
                    if (pk->yawn_cd == 0u && !pt->bgm_on) {
                        /* Cozy animated mini-yawn + droopy antennae + sleepy blink (max ~2-3/min!) */
                        pk->yawn_ticks = 25u;
                        pk->yawn_cd = (uint16_t)pet_range(pt, 420, 680);
                    } else {
                        pk->clip = (pet_range(pt, 0, 1) == 0) ? PCLIP_BOW : PCLIP_SHY;
                        pk->clip_tick = 0u;
                    }
                } else if (fg == 3u) {
                    /* Playful double cat-ear antenna flick + cheeky smirk/gasp! */
                    pk->ant_tw_l = 0.95f; pk->ant_tw_r = -0.55f;
                    pet_set_mouth(pk, (pk->d_grudge_warm > 0.30f) ? RW_MOUTH_SCOWL
                                      : (pet_range(pt, 0, 1) == 0 ? RW_MOUTH_SMUG : RW_MOUTH_GASP), 22u);
                    pet_trigger_blink(pk, true, pt);
                } else if (pk_hi > 74.0f) {
                    /* Subtle 10-16px weight-shift micro-tiptoe step! */
                    float shift = pet_randf(pt, 10.0f, 16.0f) * (pet_range(pt, 0, 1) ? 1.0f : -1.0f);
                    float nx = rw_clampf(pk->x + shift, 58.0f, pk_hi);
                    if (rw_fabsf(nx - pk->x) >= 6.0f) {
                        pk->action = ACT_STROLL; pk->state = PET_STROLL;
                        pk->beat = BEAT_EXECUTE; pk->beat_age = 0u; pk->beat_dur = 26u;
                        pk->target_x = nx; pk->use_tiptoe = true;
                    }
                }
            }

            if (pk->state_timer > 0u) pk->state_timer--;
            if (pk->state_timer == 0u && pk->clip == PCLIP_NONE && pt->caught_stage == 0u &&
                pt->sb_presence != SB_ENTERING && pt->sb_presence != SB_LEAVING) {
                /* 1.4.8 Dir B: Quiet-mode cozy corner nap when energy dips or due for a peaceful rest! */
                if (!pt->bgm_on && pk->nap_cd == 0u && pk->d_grudge_warm < 0.25f &&
                    sb->nap_stage == 0u && (pk->d_energy < 0.84f || pt->stat_naps == 0u)) {
                    pet_start_nap(pt, pk, true);
                } else {
                /* Evaluate Utility Scores for all 8 ethological actions! */
                float sc[ACT_COUNT] = {0};
                sc[ACT_REST]        = (0.14f + (1.0f - pk->d_energy) * 0.25f) * (1.0f - 0.65f * pk->hab[ACT_REST]);
                sc[ACT_VIEWER_PEEK] = (pt->viewer_cd == 0u ? (0.76f + 0.18f * pk->d_curiosity) : 0.0f)
                                      * (1.0f - 0.78f * pk->hab[ACT_VIEWER_PEEK]);
                bool has_eco = (has_jelly || has_seahorse || has_crab || has_shrimp || has_school);
                bool can_landmark = (wfx->shell_cd == 0u || wfx->spore_cd_l == 0u);
                sc[ACT_ECO_GAZE]    = ((has_eco || can_landmark) && pt->eco_cd == 0u)
                                      ? ((has_jelly ? 0.96f : (has_eco ? 0.86f : 0.78f))
                                         * (0.55f + 0.55f * pk->d_curiosity)
                                         * (1.0f - 0.68f * pk->hab[ACT_ECO_GAZE]))
                                      : 0.0f;
                sc[ACT_BUBBLE_PLAY] = (has_bub && pt->eco_cd == 0u && pk->d_grudge_warm < 0.35f)
                                      ? (0.68f * pk->d_curiosity * (1.0f - 0.75f * pk->hab[ACT_BUBBLE_PLAY]))
                                      : 0.0f;
                sc[ACT_SCHEME]      = (pk->d_grudge_warm < 0.25f && pt->grudge_cooldown == 0u)
                                      ? ((0.56f + 0.55f * pk->d_scheme_soc) * (1.0f - 0.78f * pk->hab[ACT_SCHEME]))
                                      : 0.0f;
                sc[ACT_BUDDY_CHAT]  = (sb_here && pt->social_cd == 0u && pk->d_grudge_warm < 0.25f)
                                      ? ((pt->bgm_on ? 0.92f : 0.68f) * (1.0f - 0.75f * pk->hab[ACT_BUDDY_CHAT]))
                                      : 0.0f;
                sc[ACT_STROLL]      = (pk_hi > 74.0f)
                                      ? ((sb_here ? 0.54f : 0.82f) * pk->d_energy * (1.0f - 0.68f * pk->hab[ACT_STROLL]))
                                      : 0.0f;
                sc[ACT_SULK_RECOVER] = 0.0f;

                uint8_t next_act = pet_pick_top3(pt, sc);
                pk->action = next_act;
                pk->beat = BEAT_NOTICE;
                pk->beat_age = 0u;
                pk->state_age = 0u;

                if (next_act == ACT_REST) {
                    pk->state = PET_DRIFT;
                    pk->beat = BEAT_EXECUTE;
                    pk->state_timer = (uint16_t)pet_range(pt, 34, 62); /* Brisk 1.4..2.6s living rest with micro-fidgets! */
                    pet_record_hab(pk, ACT_REST);
                } else if (next_act == ACT_VIEWER_PEEK) {
                    pk->state = PET_VIEWER_PEEK;
                    pk->beat_dur = 10u;
                    pk->attn_mode = ATTN_VIEWER;
                    pk->tgt_brow_lift = 1.6f; pk->tgt_brow_tilt = 0.25f; pk->tgt_brow_asym = 0.85f;
                    pk->tgt_lid_top = 0.06f; pk->tgt_lid_bot = 0.0f; pk->tgt_pupil_sc = 1.09f;
                    pk->tgt_ant_l = 0.68f; pk->tgt_ant_r = -0.35f;
                    pet_set_mouth(pk, RW_MOUTH_SMUG, 54u);
                    pt->viewer_cd = 190u;
                    pt->stat_viewer_peeks++;
                    pt->stat_eye_leads++;
                } else if (next_act == ACT_ECO_GAZE) {
                    pk->state = PET_ECO_WATCH;
                    pk->beat_dur = 11u;
                    bool can_shell = (wfx->shell_cd == 0u);
                    bool can_grass = (wfx->spore_cd_l == 0u);
                    bool pick_shell = false, pick_grass = false;
                    if (can_shell && can_grass) {
                        if (!has_eco || pet_range(pt, 0, 2) == 0) {
                            if (pet_range(pt, 0, 1) == 0) pick_shell = true;
                            else pick_grass = true;
                        }
                    } else if (can_shell && (!has_eco || pet_range(pt, 0, 2) == 0)) {
                        pick_shell = true;
                    } else if (can_grass && (!has_eco || pet_range(pt, 0, 2) == 0)) {
                        pick_grass = true;
                    }
                    if (pick_shell) {
                        /* Direction 2A: Stroll to Left Pink Scallop Shell (x=86) & knock it awake! */
                        pk->eco_kind = 7u; pk->attn_x = 85.0f; pk->attn_y = 252.0f;
                        pk->target_x = rw_clampf(103.0f, 52.0f, pk_hi);
                        pk->use_tiptoe = true;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 12u, RW_TH_PK_BUBBLE, 42u, false);
                    } else if (pick_grass) {
                        /* Direction 2B: Walk right up to Left Seagrass Forest (or Solo Right Coral) & rustle spores! */
                        pk->eco_kind = 8u;
                        if (!sb_visible && pk->x > 148.0f) {
                            pk->attn_x = 212.0f; pk->attn_y = 198.0f;
                            pk->target_x = 194.0f;
                        } else {
                            pk->attn_x = 42.0f; pk->attn_y = 198.0f;
                            pk->target_x = 54.0f;
                        }
                        pk->use_tiptoe = false;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 12u, RW_TH_PK_EYES, 38u, false);
                    } else if (has_jelly) {
                        pk->eco_kind = 2u; pk->attn_x = jx; pk->attn_y = jy;
                        pk->target_x = rw_clampf(jx - 16.0f, 54.0f, pk_hi);
                        pk->use_tiptoe = false;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_JELLY, 44u, false);
                    } else if (has_crab) {
                        pk->eco_kind = 4u; pk->attn_x = crx; pk->attn_y = cry;
                        pk->target_x = rw_clampf(crx - 26.0f, 54.0f, pk_hi);
                        pk->use_tiptoe = true;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_CRAB, 42u, false);
                    } else if (has_shrimp) {
                        pk->eco_kind = 5u; pk->attn_x = srx; pk->attn_y = sry;
                        pk->target_x = rw_clampf(srx + (pk->x < srx ? -22.0f : 22.0f), 54.0f, pk_hi);
                        pk->use_tiptoe = true;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_SHRIMP, 42u, false);
                    } else if (has_seahorse) {
                        pk->eco_kind = 3u; pk->attn_x = shx; pk->attn_y = shy;
                        pk->target_x = rw_clampf(shx + (pk->x < shx ? -28.0f : 28.0f), 54.0f, pk_hi);
                        pk->use_tiptoe = false;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_SEAHORSE, 42u, false);
                    } else {
                        pk->eco_kind = 6u; pk->attn_x = fsx; pk->attn_y = fsy;
                        pk->target_x = rw_clampf(fsx, 54.0f, pk_hi);
                        pk->use_tiptoe = false;
                        pet_emit_thought(pt, RW_TH_PK_DOTS, 12u, RW_TH_PK_EYES, 38u, false);
                    }
                    pk->attn_mode = ATTN_WORLD;
                    pk->tgt_brow_lift = 1.9f; pk->tgt_brow_tilt = -0.35f; pk->tgt_brow_asym = 0.0f;
                    pk->tgt_lid_top = 0.0f; pk->tgt_pupil_sc = 1.11f;
                    pk->tgt_ant_l = 0.90f; pk->tgt_ant_r = 0.95f;
                    pet_set_mouth(pk, RW_MOUTH_GASP, 16u);
                    pt->eco_cd = 96u;
                    pt->stat_eye_leads++;
                } else if (next_act == ACT_BUBBLE_PLAY) {
                    pk->state = PET_BUBBLE_PLAY;
                    pk->eco_kind = 1u;
                    pk->beat_dur = 10u;
                    pk->attn_mode = ATTN_WORLD; pk->attn_x = bx; pk->attn_y = by;
                    pk->target_x = rw_clampf(bx - 28.0f, 58.0f, pk_hi);
                    pk->use_tiptoe = true;
                    pk->tgt_brow_lift = 1.6f; pk->tgt_brow_tilt = -0.25f; pk->tgt_pupil_sc = 1.10f;
                    pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_BUBBLE, 40u, false);
                    pt->eco_cd = 128u;
                    pt->stat_eye_leads++;
                } else if (next_act == ACT_SCHEME) {
                    /* Signature Plankton Secret Plan! Shifty side-eye check if SB is here, else smug plot! */
                    pk->state = PET_SOCIAL;
                    pk->beat_dur = 14u;
                    pk->attn_mode = sb_here ? ATTN_SIDE_EYE : ATTN_VIEWER;
                    pk->tgt_brow_lift = -0.5f; pk->tgt_brow_tilt = 0.85f; pk->tgt_brow_asym = 0.55f;
                    pk->tgt_lid_top = 0.28f; pk->tgt_lid_bot = 0.14f; pk->tgt_pupil_sc = 0.94f;
                    pet_emit_thought(pt, RW_TH_PK_DOTS, 16u, RW_TH_PK_BULB, 46u, true);
                    pt->stat_eye_leads++;
                } else if (next_act == ACT_BUDDY_CHAT) {
                    pk->state = PET_FOLLOW;
                    pk->beat_dur = 10u;
                    pk->attn_mode = ATTN_PARTNER;
                    pk->target_x = rw_clampf(sb->x - 116.0f, 60.0f, pk_hi);
                    pk->use_tiptoe = (pet_range(pt, 0, 1) == 0);
                    pk->social_sub = (uint8_t)pet_range(pt, 0, 2);
                    pk->tgt_brow_lift = 1.1f; pk->tgt_brow_tilt = 0.30f; pk->tgt_pupil_sc = 1.06f;
                    pt->social_cd = 150u;
                    pet_emit_thought(pt, RW_TH_PK_DOTS, 14u, RW_TH_PK_FRIEND, 36u, false);
                    pt->stat_eye_leads++;
                } else { /* ACT_STROLL */
                    pk->state = PET_STROLL;
                    pk->beat_dur = 11u;
                    float nx = pet_randf(pt, 58.0f, pk_hi);
                    if (rw_fabsf(nx - pk->x) < 22.0f) {
                        nx = (pk->x < 0.5f * (58.0f + pk_hi)) ? pk_hi : 58.0f;
                    }
                    pk->target_x = rw_clampf(nx, 58.0f, pk_hi);
                    pk->use_tiptoe = (pet_range(pt, 0, 3) == 0);
                    pk->attn_mode = ATTN_WORLD; pk->attn_x = pk->target_x; pk->attn_y = 182.0f;
                    pk->tgt_brow_lift = 0.9f; pk->tgt_brow_tilt = 0.40f; pk->tgt_pupil_sc = 1.04f;
                    pt->stat_eye_leads++;
                }
                }
            }

        /* --- B. 4-Beat Execution for Active Plankton Action --- */
        } else if (pk->beat == BEAT_NOTICE) {
            /* Pure Eye-Lead: body stays grounded & still while eyes & brow clearly react first! */
            if (pk->beat_age >= pk->beat_dur) {
                pk->beat = BEAT_ANTICIPATE;
                pk->beat_age = 0u;
                pk->beat_dur = 7u;
                pet_trigger_blink(pk, false, pt);
                /* Check if facing flip is needed for execute beat */
                if (pk->action == ACT_ECO_GAZE || pk->action == ACT_BUBBLE_PLAY ||
                    pk->action == ACT_STROLL || pk->action == ACT_BUDDY_CHAT) {
                    float dx = pk->target_x - pk->x;
                    if (rw_fabsf(dx) > 6.0f) {
                        int8_t dir = (dx > 0.0f) ? 1 : -1;
                        pet_request_face(pk, dir, pk->state, pt);
                    }
                } else if (pk->action == ACT_SCHEME) {
                    pet_request_face(pk, 1, PET_SOCIAL, pt);
                } else if (pk->action == ACT_SULK_RECOVER) {
                    /* Angry retreat left! */
                    pk->target_x = rw_clampf(pk->x - 36.0f, 58.0f, pk_hi);
                    if (pk->x - pk->target_x > 10.0f) pet_request_face(pk, -1, PET_SULK, pt);
                }
            }
        } else if (pk->beat == BEAT_ANTICIPATE) {
            if (pk->beat_age >= pk->beat_dur) {
                pk->beat = BEAT_EXECUTE;
                pk->beat_age = 0u;
                if (pk->action == ACT_VIEWER_PEEK) {
                    pk->beat_dur = (uint16_t)pet_range(pt, 42, 58); /* 1.8..2.4s warm eye contact! */
                    pk->tgt_brow_asym = (pet_range(pt, 0, 1) == 0) ? 0.92f : -0.82f;
                    pk->tgt_lid_top = 0.24f; pk->tgt_lid_bot = 0.12f;
                    pet_trigger_blink(pk, true, pt);
                } else if (pk->action == ACT_SCHEME) {
                    pk->beat_dur = 60u;
                    pk->clip = PCLIP_SCHEME; pk->clip_tick = 0u;
                    pk->d_scheme_soc = 0.10f;
                    pt->stat_holo_schemes++;
                } else if (pk->action == ACT_SULK_RECOVER) {
                    pk->beat_dur = 84u;
                    pk->use_tiptoe = false;
                } else if (pk->action == ACT_ECO_GAZE && (pk->eco_kind == 7u || pk->eco_kind == 8u)) {
                    pk->beat_dur = 128u;
                } else {
                    pk->beat_dur = 104u;
                }
            }
        } else if (pk->beat == BEAT_EXECUTE) {
            if (pk->action == ACT_VIEWER_PEEK) {
                pk->attn_mode = ATTN_VIEWER;
                /* Subtle curious brow bounce mid-peek! */
                if (pk->beat_age == 22u) {
                    pk->tgt_brow_lift = 1.8f; pk->tgt_lid_top = 0.04f;
                    pet_trigger_blink(pk, false, pt);
                }
                if (pk->beat_age >= pk->beat_dur) {
                    pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 14u;
                }
            } else if (pk->action == ACT_STROLL) {
                float dest = rw_clampf(pk->target_x, 58.0f, pk_hi);
                float dx = dest - pk->x;
                if (rw_fabsf(dx) <= 2.5f || pk->beat_age >= pk->beat_dur) {
                    pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 16u;
                } else {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (pk->face != dir) {
                        pet_request_face(pk, dir, PET_STROLL, pt);
                    } else {
                        pet_drive_walk(pk, dir, pk->use_tiptoe ? 0.80f : 1.18f, rw_fabsf(dx), true, true);
                    }
                }
            } else if (pk->action == ACT_ECO_GAZE || pk->action == ACT_BUBBLE_PLAY) {
                float ex = (pk->eco_kind == 2u && has_jelly) ? jx
                         : (pk->eco_kind == 3u && has_seahorse) ? shx
                         : (pk->eco_kind == 4u && has_crab) ? crx
                         : (pk->eco_kind == 5u && has_shrimp) ? srx
                         : (pk->eco_kind == 6u && has_school) ? fsx
                         : (pk->eco_kind == 7u) ? 85.0f
                         : (pk->eco_kind == 8u) ? ((pk->target_x > 140.0f) ? 214.0f : 40.0f)
                         : (pk->eco_kind == 1u && has_bub) ? bx : pk->target_x;
                float ey = (pk->eco_kind == 2u && has_jelly) ? jy
                         : (pk->eco_kind == 3u && has_seahorse) ? shy
                         : (pk->eco_kind == 4u && has_crab) ? cry
                         : (pk->eco_kind == 5u && has_shrimp) ? sry
                         : (pk->eco_kind == 6u && has_school) ? fsy
                         : (pk->eco_kind == 7u) ? ((wfx->shell_burst_age > 10u) ? 74.0f : 252.0f)
                         : (pk->eco_kind == 8u) ? (has_spore ? 86.0f : 198.0f)
                         : (pk->eco_kind == 1u && has_bub) ? by : 120.0f;
                pk->attn_mode = ATTN_WORLD; pk->attn_x = ex; pk->attn_y = ey;
                float dest;
                if (pk->eco_kind == 7u || pk->eco_kind == 8u) {
                    dest = rw_clampf(pk->target_x, 52.0f, pk_hi);
                } else {
                    float stand_off = (pk->eco_kind == 2u || pk->eco_kind == 6u) ? 16.0f : 24.0f;
                    dest = rw_clampf(ex + (pk->x < ex ? -stand_off : stand_off), 54.0f, pk_hi);
                }
                float dx = dest - pk->x;
                unsigned walk_lim = (pk->eco_kind == 7u || pk->eco_kind == 8u) ? 80u : 52u;
                if (pk->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && pk->beat_age < walk_lim) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (pk->face != dir) pet_request_face(pk, dir, pk->state, pt);
                    else {
                        pet_drive_walk(pk, dir, pk->use_tiptoe ? 0.86f : 1.24f, rw_fabsf(dx), true, true);
                    }
                } else if (pk->clip == PCLIP_NONE && pk->beat_age < pk->beat_dur - 18u) {
                    int8_t look_dir = (pk->eco_kind == 7u) ? -1
                                    : (pk->eco_kind == 8u) ? ((pk->target_x > 140.0f) ? 1 : -1)
                                    : (rw_fabsf(ex - pk->x) > 14.0f) ? ((ex >= pk->x) ? 1 : -1) : pk->face;
                    if (pk->face != look_dir) {
                        pet_request_face(pk, look_dir, pk->state, pt);
                    } else {
                        if (pk->eco_kind == 2u || pk->eco_kind == 6u) {
                            pk->clip = PCLIP_LOOKUP; pk->clip_tick = 0u;
                            if (pk->eco_kind == 2u && sb_here && sb->action == ACT_REST) {
                                sb->attn_mode = ATTN_WORLD; sb->attn_x = jx; sb->attn_y = jy;
                                sb->tgt_pupil_sc = 1.12f;
                                pet_emit_thought(pt, RW_TH_BOTH_JELLY, 50u, 0u, 0u, true);
                            }
                        } else if (pk->eco_kind == 7u) {
                            /* Knock the Left Pink Scallop Shell -> unleash pearl star & 6-bubble fountain! */
                            pk->clip = (pet_range(pt, 0, 1) == 0) ? PCLIP_REACH : PCLIP_PEER;
                            pk->clip_tick = 0u;
                            pk->beat_age = pk->beat_dur - 16u;
                        } else if (pk->eco_kind == 8u) {
                            /* Reach into seagrass / coral -> physically bend blades & shake loose glowing spores! */
                            pk->clip = (pk->target_x > 140.0f) ? PCLIP_SCAN : PCLIP_REACH;
                            pk->clip_tick = 0u;
                            pk->beat_age = pk->beat_dur - 16u;
                        } else if (pk->eco_kind == 1u) {
                            pk->clip = PCLIP_REACH;
                            pk->clip_tick = 0u;
                        } else {
                            pk->clip = (pk->eco_kind == 3u) ? PCLIP_LOOKUP : PCLIP_PEER;
                            pk->clip_tick = 0u;
                        }
                    }
                }
                /* Trigger exact landmark causal burst right at clip apex! */
                if (pk->eco_kind == 7u && (pk->clip == PCLIP_REACH || pk->clip == PCLIP_PEER) &&
                    pk->clip_tick == 14u && wfx->shell_burst_age == 0u) {
                    wfx->shell_burst_age = 1u;
                    wfx->shell_cd = 170u;
                    pt->stat_world_events++;
                    if (sb_here && sb->action == ACT_REST && sb->clip == PCLIP_NONE && sb->state != PET_TURN) {
                        sb->attn_mode = ATTN_WORLD; sb->attn_x = 86.0f; sb->attn_y = 84.0f;
                        sb->clip = SCLIP_APPLAUSE; sb->clip_tick = 0u;
                    }
                } else if (pk->eco_kind == 8u && (pk->clip == PCLIP_REACH || pk->clip == PCLIP_SCAN) &&
                           pk->clip_tick == 13u) {
                    if (pk->target_x > 140.0f) {
                        pet_spawn_spores(pt, 210.0f, 196.0f, 4);
                    } else {
                        wfx->grass_vel_l -= 4.8f;
                        pet_spawn_spores(pt, 46.0f, 204.0f, 4);
                    }
                    wfx->spore_cd_l = 140u;
                }
                if (pk->beat_age >= pk->beat_dur && pk->clip == PCLIP_NONE) {
                    pk->d_curiosity = 0.12f;
                    pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 18u;
                }
            } else if (pk->action == ACT_SCHEME) {
                /* Track live Secret Formula Hologram position in front of Plankton's rubbing hands! */
                float fdir_h = (pk->face > 0) ? 1.0f : -1.0f;
                float pdir_h = (pk->x + fdir_h * 52.0f > 282.0f || pk->x + fdir_h * 52.0f < 18.0f) ? -fdir_h : fdir_h;
                pt->holo_x = rw_clampf(pk->x + pdir_h * 41.0f, 26.0f, 274.0f);
                pt->holo_y = 160.5f + 1.3f * rw_sinf((float)pt->step_count * 0.20f);
                /* SIGNATURE FAILURE/INTERRUPTION REACTION!
                 * At tick 26 of scheming, if SpongeBob is visiting & nearby, he innocently chimes in! */
                if (sb_here && pk->beat_age == 26u && sb->clip == PCLIP_NONE && sb->nap_stage == 0u &&
                    (sb->action == ACT_REST || sb->action == ACT_STROLL || sb->action == ACT_BUBBLE_PLAY) &&
                    pt->grudge_cooldown == 0u) {
                    /* SpongeBob cheerfully interrupts Plankton's secret scheme! */
                    sb->action = ACT_BUDDY_CHAT; sb->state = PET_SOCIAL;
                    sb->beat = BEAT_EXECUTE; sb->beat_age = 0u; sb->beat_dur = 48u;
                    sb->attn_mode = ATTN_PARTNER;
                    if (sb->face < 0) { sb->clip = SCLIP_GREET; sb->clip_tick = 0u; }
                    pet_emit_thought(pt, RW_TH_SB_QUESTION, 26u, 0u, 0u, true);
                }
                /* 12 ticks later, Plankton REACTS: hologram short-circuits & shatters + 45s grudge! */
                if (sb_here && pk->beat_age == 38u && sb->state == PET_SOCIAL && pt->grudge_cooldown == 0u) {
                    pt->holo_burst_age = 1u; /* "滋啦！" Secret Formula Hologram shatters into glitch sparks! */
                    pk->clip = PCLIP_STARTLE; pk->clip_tick = 0u; /* Startled jump before furious glare! */
                    pk->d_grudge_warm = 0.98f; /* Triggers ~48-second Grudge Memory! */
                    pt->scheme_interrupted = true;
                    pt->grudge_cooldown = 860u;
                    pt->stat_grudge_events++;
                    pk->action = ACT_SULK_RECOVER;
                    pk->state = PET_SULK;
                    pk->beat = BEAT_NOTICE; /* Startle + furious glare BEFORE retreating left! */
                    pk->beat_age = 0u;
                    pk->beat_dur = 28u;
                    pk->attn_mode = ATTN_SIDE_EYE;
                    pk->tgt_brow_tilt = 1.12f; pk->tgt_brow_lift = -1.65f; pk->tgt_brow_asym = 0.25f;
                    pk->tgt_lid_top = 0.40f; pk->tgt_lid_bot = 0.22f; pk->tgt_pupil_sc = 0.88f;
                    pet_emit_thought(pt, RW_TH_PK_EXCLAIM, 22u, RW_TH_PK_SWEAT, 34u, true);
                } else if (pk->beat_age >= pk->beat_dur && pk->clip == PCLIP_NONE) {
                    if (!sb_here) pet_emit_thought(pt, RW_TH_PK_NOTE, 26u, 0u, 0u, false);
                    pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 16u;
                }
            } else if (pk->action == ACT_SULK_RECOVER) {
                /* Grumpy retreat left to sulk with furious V-brow & suspicious side-eye! */
                float dest = rw_clampf(pk->target_x, 58.0f, pk_hi);
                float dx = dest - pk->x;
                if (rw_fabsf(dx) > 3.0f && pk->beat_age < 40u) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (pk->face != dir) pet_request_face(pk, dir, PET_SULK, pt);
                    else {
                        pet_drive_walk(pk, dir, 1.20f, rw_fabsf(dx), true, true);
                    }
                } else {
                    /* Turn back or stay sulking left, glaring sideways with angry V-brow! */
                    pk->attn_mode = ATTN_SIDE_EYE;
                    pk->tgt_brow_tilt = 1.05f; pk->tgt_brow_lift = -1.45f;
                    pk->tgt_lid_top = 0.36f; pk->tgt_lid_bot = 0.18f;
                    if (pk->beat_age >= pk->beat_dur) {
                        pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 20u;
                    }
                }
            } else if (pk->action == ACT_BUDDY_CHAT) {
                float dest = rw_clampf(pk->target_x, 60.0f, pk_hi);
                float dx = dest - pk->x;
                if (pk->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && pk->beat_age < 42u) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (pk->face != dir) pet_request_face(pk, dir, PET_FOLLOW, pt);
                    else {
                        pet_drive_walk(pk, dir, pk->use_tiptoe ? 0.80f : 1.18f, rw_fabsf(dx), true, true);
                    }
                } else if (pk->clip == PCLIP_NONE && pk->beat_age < 64u) {
                    if (pk->face < 0) {
                        pet_request_face(pk, 1, PET_SOCIAL, pt);
                    } else {
                        pk->state = PET_SOCIAL;
                        if (pk->social_sub == 0u) {
                            pk->clip = PCLIP_PROUD; pk->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_PK_NOTE, 28u, 0u, 0u, false);
                            if (sb->action == ACT_REST && sb->state != PET_TURN) {
                                sb->action = ACT_BUDDY_CHAT; sb->state = PET_SOCIAL;
                                sb->beat = BEAT_EXECUTE; sb->beat_age = 0u; sb->beat_dur = 38u;
                                sb->clip = SCLIP_APPLAUSE; sb->clip_tick = 0u;
                            }
                        } else if (pk->social_sub == 1u) {
                            pk->clip = PCLIP_BOW; pk->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_PK_HEART, 28u, 0u, 0u, false);
                            if (sb->action == ACT_REST) sb->tgt_lid_bot = 0.34f;
                        } else {
                            pk->clip = PCLIP_SHY; pk->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_PK_SWEAT, 24u, 0u, 0u, false);
                            if (sb->action == ACT_REST && sb->state != PET_TURN) {
                                sb->action = ACT_BUDDY_CHAT; sb->state = PET_SOCIAL;
                                sb->beat = BEAT_EXECUTE; sb->beat_age = 0u; sb->beat_dur = 38u;
                                sb->clip = SCLIP_OFFER; sb->clip_tick = 0u;
                            }
                        }
                        pk->beat_age = 66u; /* Trigger settle once clip finishes */
                    }
                } else if (pk->clip == PCLIP_NONE) {
                    pk->beat = BEAT_SETTLE; pk->beat_age = 0u; pk->beat_dur = 18u;
                }
            }
        } else { /* BEAT_SETTLE */
            if (pk->beat_age == 1u) pet_trigger_blink(pk, false, pt);
            pet_apply_pk_mood(pk, t_sec);
            if (pk->beat_age >= pk->beat_dur && pk->clip == PCLIP_NONE) {
                pet_record_hab(pk, pk->action);
                pk->action = ACT_REST;
                pk->state = PET_DRIFT;
                pk->beat = BEAT_EXECUTE;
                pk->state_age = 0u;
                /* Lively micro-fidget pause (1.4..2.8s, never a frozen statue!) */
                pk->state_timer = (uint16_t)pet_range(pt, 34, 66);
            }
        }
    }

    /* =====================================================================
     * 4. SPONGEBOB GUEST ENTRY / CO-STAR AI / TURN-RIGHT WALK-OUT LIFECYCLE
     * ===================================================================== */
    sb->state_age++;
    sb->beat_age++;
    if (pt->sb_presence == SB_AWAY) {
        /* Off-screen: keep dormant */
        sb->vx = 0.0f;
        sb->clip = PCLIP_NONE;
        sb->face_rig_ok = false;
    } else if (pt->sb_presence == SB_ENTERING) {
        /* Smooth grounded walk-IN from right glass (face=-1, CLIP_SB_WALK_L) */
        if (sb->state == PET_TURN) {
            if (++sb->clip_tick >= pet_sb_clip_len(sb->clip)) {
                sb->face = sb->want_face;
                sb->clip = PCLIP_NONE; sb->clip_tick = 0u;
                sb->state = PET_STROLL; sb->state_age = 0u;
            }
        } else {
            float dest = rw_clampf(sb->target_x, pk->x + MIN_SEP, 232.0f);
            float dx = dest - sb->x;
            if (sb->x > dest + 2.5f) {
                if (sb->face > 0) {
                    pet_request_face(sb, -1, PET_STROLL, pt);
                } else {
                    pet_drive_walk(sb, -1, pt->feed_active ? 1.65f : 1.44f, rw_fabsf(dx), true, false);
                }
            } else {
                /* Arrived warmly! Transition cleanly into co-star duo SB_HERE! */
                pt->sb_presence = SB_HERE;
                pt->visit_timer = (uint16_t)pet_range(pt, pt->bgm_on ? 1080 : 760,
                                                          pt->bgm_on ? 1420 : 1080);
                sb->vx = 0.0f;
                sb->state_age = 0u;
                sb->attn_mode = ATTN_PARTNER;
                if (pt->feed_active) {
                    sb->state = PET_FEED_CHASE; sb->action = ACT_REST; sb->beat = BEAT_EXECUTE;
                    sb->clip = SCLIP_CHEER; sb->clip_tick = 0u;
                } else {
                    sb->action = ACT_REST; sb->state = PET_DRIFT; sb->beat = BEAT_EXECUTE;
                    sb->state_timer = (uint16_t)pet_range(pt, 32, 54);
                    sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
                    pet_emit_thought(pt, RW_TH_SB_FRIEND, 34u, 0u, 0u, true);
                    if (pk->nap_stage > 0u) {
                        /* SpongeBob's cheerful arrival greeting pops Plankton's sleep snot-bubble! */
                        pet_wake_actor(pt, pk, true, true, sb->x, 145.0f);
                    } else if (pk->action == ACT_REST && pk->clip == PCLIP_NONE) {
                        pk->attn_mode = ATTN_PARTNER;
                        if (pk->face < 0) pet_request_face(pk, 1, PET_DRIFT, pt);
                        else { pk->clip = PCLIP_BOW; pk->clip_tick = 0u; }
                    }
                }
            }
        }
    } else if (pt->sb_presence == SB_LEAVING) {
        /* Warm Farewell Wave -> Smooth Turn RIGHT (face=+1) -> Walk Forward OUT Right (ZERO backward walk!) */
        if (sb->state == PET_TURN) {
            if (++sb->clip_tick >= pet_sb_clip_len(sb->clip)) {
                sb->face = sb->want_face;
                sb->clip = PCLIP_NONE; sb->clip_tick = 0u;
                sb->state = sb->next_state; sb->state_age = 0u;
                if (pt->sb_leave_stage == 0u && sb->face < 0) {
                    sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
                    pet_emit_thought(pt, RW_TH_SB_HEART, 34u, 0u, 0u, true);
                } else if (pt->sb_leave_stage == 1u && sb->face > 0) {
                    pt->sb_leave_stage = 2u;
                }
            }
        } else if (pt->sb_leave_stage == 0u) {
            /* Stage 0: wait for farewell wave clip to finish, then turn RIGHT! */
            if (sb->clip == PCLIP_NONE && sb->state_age >= 8u) {
                pt->sb_leave_stage = 1u;
                if (!pet_request_face(sb, 1, PET_STROLL, pt)) {
                    pt->sb_leave_stage = 2u;
                }
            }
        } else if (pt->sb_leave_stage == 1u) {
            if (sb->face > 0) pt->sb_leave_stage = 2u;
            else pet_request_face(sb, 1, PET_STROLL, pt);
        } else {
            /* Stage 2: walk forward RIGHT (face=+1, CLIP_SB_WALK_R) cleanly off screen! */
            pet_drive_walk(sb, 1, 1.46f, 999.0f, false, false);
            if (sb->x >= 352.0f) {
                pt->sb_presence = SB_AWAY;
                pt->sb_leave_stage = 0u;
                pt->visit_timer = (uint16_t)pet_range(pt, 540, 900); /* 22..38s calm solo Plankton stretch! */
                sb->vx = 0.0f; sb->clip = PCLIP_NONE;
                sb->action = ACT_REST; sb->state = PET_DRIFT; sb->beat = BEAT_EXECUTE;
                sb->face_rig_ok = false;
                pet_trigger_blink(pk, false, pt);
                pk->state_timer = (uint16_t)pet_range(pt, 28, 48);
            }
        }
    } else if (sb->state == PET_TURN) {
        if (++sb->clip_tick >= pet_sb_clip_len(sb->clip)) {
            sb->face = sb->want_face;
            sb->clip = PCLIP_NONE;
            sb->clip_tick = 0u;
            sb->state = sb->next_state;
            sb->state_age = 0u;
        }
    } else if (!pt->feed_active && !pt->tap_active && sb->nap_stage > 0u) {
        /* 1.4.8 Dir B: SpongeBob Cozy Standing Nap (Drowsy Half-Lid -> Breathing Snot-Bubble + zZ) */
        sb->vx = 0.0f;
        sb->nap_age++;
        sb->d_energy = rw_clampf(sb->d_energy + 0.0065f, 0.0f, 1.0f);
        if (sb->nap_stage == 1u) {
            sb->tgt_lid_top = 0.35f;
            if (sb->nap_age >= 16u) {
                sb->nap_stage = 2u;
                sb->nap_age = 0u;
            }
        } else {
            sb->tgt_lid_top = 0.90f;
            if (sb->nap_age >= sb->nap_dur) {
                pet_wake_actor(pt, sb, false, false, pk->x, 150.0f);
            }
        }
    } else if (!pt->feed_active && !pt->tap_active) {
        const float sb_lo = rw_maxf(152.0f, pk->x + MIN_SEP);

        /* --- A. Lively Micro-Fidget Living Presence (ACT_REST) --- */
        if (sb->action == ACT_REST) {
            pet_apply_sb_mood(sb, pk, t_sec);
            /* Continuous warm real-time eye tracking while calmly resting! */
            if (has_soap) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = soap_x; sb->attn_y = soap_y;
                sb->tgt_lid_bot = 0.24f;
            } else if (wfx->shell_burst_age > 0u && wfx->shell_burst_age < 66u) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = 86.0f; sb->attn_y = 78.0f;
            } else if (has_spore) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = sp_x; sb->attn_y = sp_y;
            } else if (pk->action == ACT_ECO_GAZE && pk->eco_kind == 2u && has_jelly) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = jx; sb->attn_y = jy;
            } else if (has_jelly && (pt->step_count % 76u) < 42u) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = jx; sb->attn_y = jy;
            } else if (has_sb_bub && (pt->step_count % 64u) < 30u) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = sbx; sb->attn_y = sby;
            } else if (has_crab && crx >= 132.0f && (pt->step_count % 84u) < 36u) {
                sb->attn_mode = ATTN_WORLD; sb->attn_x = crx; sb->attn_y = cry;
            } else {
                sb->attn_mode = ATTN_PARTNER;
            }

            /* High-Frequency SpongeBob Micro-Fidgets (Blow Soap Bubbles, Nod, Clap, Yawn, Foot-Shift!) */
            if (sb->fidget_cd > 0u) sb->fidget_cd--;
            if (sb->fidget_cd == 0u && sb->clip == PCLIP_NONE && sb->state != PET_TURN &&
                sb->yawn_ticks == 0u && sb->blow_ticks == 0u && pt->caught_stage == 0u &&
                (pt->visit_timer > 0u || pk->d_grudge_warm >= 0.30f)) {
                uint8_t fg = (uint8_t)pet_range(pt, 0, 4);
                if (fg == sb->last_fidget) fg = (uint8_t)((fg + 1u) % 5u);
                sb->last_fidget = fg;
                sb->fidget_cd = (uint16_t)pet_range(pt, 24, 48);
                pt->stat_fidgets++;
                if (fg == 0u && sb->blow_cd == 0u && !(sb->face > 0 && sb->x > 240.0f)) {
                    /* 1.4.7 Signature Bikini Bottom Bubble-Wand Show right in place! */
                    if (pk->nap_stage == 2u && sb->face > 0) {
                        pet_request_face(sb, -1, PET_DRIFT, pt);
                    } else {
                        pet_start_sb_blow(pt);
                    }
                } else if (pk->nap_stage == 2u && sb->blow_cd < 90u && sb->face < 0) {
                    /* Playful buddy gag: blow a drifting bubble right toward sleeping Plankton's nose! */
                    pet_start_sb_blow(pt);
                } else if (fg == 0u || fg == 1u) {
                    /* Quick cheerful full-body micro-gesture (1.4.5 bidirectional L & R!) */
                    int sub = pet_range(pt, 0, 3);
                    if (sub == 0) sb->clip = SCLIP_NOD;
                    else if (sub == 1) sb->clip = SCLIP_PUZZLED;
                    else if (sub == 2) sb->clip = SCLIP_APPLAUSE;
                    else sb->clip = SCLIP_EXPLAIN;
                    sb->clip_tick = 0u;
                } else if (fg == 2u) {
                    if (sb->yawn_cd == 0u && !pt->bgm_on) {
                        /* Cozy little yawn + sleepy eyelids (natural ~18-30s spacing!) */
                        sb->yawn_ticks = 25u;
                        sb->yawn_cd = (uint16_t)pet_range(pt, 440, 720);
                    } else {
                        sb->clip = (pet_range(pt, 0, 1) == 0) ? SCLIP_APPLAUSE : SCLIP_NOD;
                        sb->clip_tick = 0u;
                    }
                } else if (fg == 3u) {
                    /* Radiant happy laugh + quick friendly peek out the glass! */
                    sb->attn_mode = ATTN_VIEWER;
                    sb->tgt_lid_bot = 0.36f;
                    pet_set_mouth(sb, RW_MOUTH_WHISTLE, 26u);
                    pet_trigger_blink(sb, true, pt);
                } else if (246.0f - sb_lo >= 16.0f) {
                    /* Quick 10-16px lively foot-shift step! */
                    float shift = pet_randf(pt, 10.0f, 16.0f) * (pet_range(pt, 0, 1) ? 1.0f : -1.0f);
                    float nx = rw_clampf(sb->x + shift, sb_lo, 246.0f);
                    if (rw_fabsf(nx - sb->x) >= 6.0f) {
                        sb->action = ACT_STROLL; sb->state = PET_STROLL;
                        sb->beat = BEAT_EXECUTE; sb->beat_age = 0u; sb->beat_dur = 26u;
                        sb->target_x = nx;
                    }
                }
            }

            /* Immediate empathetic reaction when Plankton just stormed off in a grudge! */
            if (pt->scheme_interrupted && sb->clip == PCLIP_NONE && pk->beat == BEAT_EXECUTE) {
                pt->scheme_interrupted = false;
                sb->action = ACT_SULK_RECOVER;
                sb->state = PET_SOCIAL;
                sb->beat = BEAT_NOTICE;
                sb->beat_age = 0u;
                sb->beat_dur = 10u;
                sb->social_sub = 0u;
                sb->attn_mode = ATTN_PARTNER;
                sb->tgt_lid_top = 0.22f; sb->tgt_lid_bot = 0.0f;
                pet_set_mouth(sb, RW_MOUTH_GASP, 14u);
            }

            if (sb->action == ACT_REST) {
                if (sb->state_timer > 0u) sb->state_timer--;
                if (sb->state_timer == 0u && sb->clip == PCLIP_NONE && sb->blow_ticks == 0u &&
                    pt->caught_stage == 0u && (pt->visit_timer > 0u || pk->d_grudge_warm >= 0.30f)) {
                    if (!pt->bgm_on && sb->nap_cd == 0u && pk->nap_stage == 0u &&
                        pk->d_grudge_warm < 0.25f && pt->visit_timer > 180u && sb->d_energy < 0.76f) {
                        pet_start_nap(pt, sb, false);
                    } else {
                    const bool sb_has_eco = (has_jelly ||
                                             (has_crab && crx >= 132.0f) ||
                                             (has_shrimp && srx >= 130.0f) ||
                                             (has_seahorse && shx >= 126.0f) ||
                                             (has_school && fsx >= 120.0f));
                    const bool sb_can_coral = (wfx->spore_cd_r == 0u);
                    float sc[ACT_COUNT] = {0};
                    sc[ACT_REST]        = (0.14f + (1.0f - sb->d_energy) * 0.22f) * (1.0f - 0.65f * sb->hab[ACT_REST]);
                    sc[ACT_VIEWER_PEEK] = (pt->viewer_cd == 0u ? 0.74f : 0.0f) * (1.0f - 0.80f * sb->hab[ACT_VIEWER_PEEK]);
                    sc[ACT_ECO_GAZE]    = (sb_has_eco || sb_can_coral)
                                          ? ((has_jelly ? 1.12f : (sb_has_eco ? 0.84f : 0.76f))
                                             * (0.55f + 0.55f * sb->d_curiosity)
                                             * (1.0f - 0.68f * sb->hab[ACT_ECO_GAZE]))
                                          : 0.0f;
                    sc[ACT_BUBBLE_PLAY] = ((has_sb_bub || sb->blow_cd == 0u) && pk->d_grudge_warm < 0.32f)
                                          ? (((sb->blow_cd == 0u ? 0.88f : 0.76f) + 0.24f * sb->d_curiosity)
                                             * (1.0f - 0.72f * sb->hab[ACT_BUBBLE_PLAY]))
                                          : 0.0f;
                    sc[ACT_SCHEME]      = (pk->d_grudge_warm < 0.35f)
                                          ? ((pt->bgm_on ? 1.35f : 1.0f) * (0.68f + 0.32f * sb->d_energy) * (1.0f - 0.78f * sb->hab[ACT_SCHEME]))
                                          : 0.0f;
                    sc[ACT_BUDDY_CHAT]  = (pt->social_cd == 0u && pk->d_grudge_warm < 0.28f)
                                          ? ((pt->bgm_on ? 1.35f : 1.0f) * (0.70f + 0.35f * sb->d_scheme_soc) * (1.0f - 0.74f * sb->hab[ACT_BUDDY_CHAT]))
                                          : 0.0f;
                    sc[ACT_STROLL]      = (246.0f - sb_lo >= 18.0f)
                                          ? ((0.66f + 0.24f * sb->d_energy) * (1.0f - 0.68f * sb->hab[ACT_STROLL]))
                                          : 0.0f;
                    sc[ACT_SULK_RECOVER] = (pk->d_grudge_warm > 0.34f && pk->d_grudge_warm < 0.78f && pk->action == ACT_REST)
                                           ? (0.96f * (1.0f - 0.85f * sb->hab[ACT_SULK_RECOVER]))
                                           : 0.0f;

                    uint8_t next_act = pet_pick_top3(pt, sc);
                    sb->action = next_act;
                    sb->beat = BEAT_NOTICE;
                    sb->beat_age = 0u;
                    sb->state_age = 0u;

                    if (next_act == ACT_REST) {
                        sb->state = PET_DRIFT; sb->beat = BEAT_EXECUTE;
                        sb->state_timer = (uint16_t)pet_range(pt, 34, 62); /* Brisk 1.4..2.6s living rest with micro-fidgets! */
                        pet_record_hab(sb, ACT_REST);
                    } else if (next_act == ACT_VIEWER_PEEK) {
                        sb->state = PET_VIEWER_PEEK;
                        sb->beat_dur = 10u;
                        sb->social_sub = (uint8_t)pet_range(pt, 0, 1);
                        sb->attn_mode = ATTN_VIEWER;
                        sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.36f;
                        sb->tgt_pupil_sc = 1.09f;
                        pet_set_mouth(sb, RW_MOUTH_WHISTLE, 56u); /* Radiant D-laugh at viewer! */
                        pt->viewer_cd = 190u;
                        pt->stat_viewer_peeks++;
                        pt->stat_eye_leads++;
                    } else if (next_act == ACT_BUBBLE_PLAY) {
                        sb->state = PET_BUBBLE_PLAY;
                        sb->beat_dur = 10u;
                        if (sb->blow_cd == 0u && (!has_sb_bub || pet_range(pt, 0, 2) > 0)) {
                            /* 1.4.7 Dedicated Bubble-Wand Performance (blow bubbles toward Plankton or reef!) */
                            sb->eco_kind = 9u;
                            sb->social_sub = (uint8_t)pet_range(pt, 0, 1); /* 0=blow left toward PK, 1=blow right across reef! */
                            float spot = (sb->social_sub == 0u)
                                       ? rw_clampf(pk->x + 116.0f, sb_lo, 228.0f)
                                       : rw_clampf(rw_maxf(sb->x + 8.0f, 208.0f), sb_lo, 226.0f);
                            sb->target_x = spot;
                            sb->attn_mode = (sb->social_sub == 0u) ? ATTN_PARTNER : ATTN_WORLD;
                            sb->attn_x = (sb->social_sub == 0u) ? pk->x : 258.0f;
                            sb->attn_y = 148.0f;
                        } else {
                            sb->eco_kind = 1u;
                            sb->attn_mode = ATTN_WORLD; sb->attn_x = sbx; sb->attn_y = sby;
                            sb->target_x = rw_clampf(sbx + (sb->x > sbx ? 16.0f : -16.0f), sb_lo, 244.0f);
                            sb->social_sub = (uint8_t)pet_range(pt, 0, 2);
                        }
                        sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.22f; sb->tgt_pupil_sc = 1.10f;
                        pet_emit_thought(pt, RW_TH_SB_DOTS, 12u, RW_TH_SB_BUBBLE, 42u, false);
                        pt->stat_eye_leads++;
                    } else if (next_act == ACT_ECO_GAZE) {
                        sb->state = PET_ECO_WATCH;
                        sb->beat_dur = 10u;
                        sb->social_sub = (uint8_t)pet_range(pt, 0, 2);
                        bool pick_coral = (wfx->spore_cd_r == 0u) && (!sb_has_eco || pet_range(pt, 0, 3) == 0);
                        if (pick_coral) {
                            /* Direction 2: Explore Right Seagrass & Coral Bush -> bend blades & rustle glowing spores! */
                            sb->eco_kind = 8u; sb->attn_x = 256.0f; sb->attn_y = 196.0f;
                            sb->target_x = rw_clampf(238.0f, sb_lo, 244.0f);
                            pet_emit_thought(pt, RW_TH_SB_DOTS, 12u, RW_TH_SB_EYES, 36u, false);
                        } else if (has_jelly) {
                            sb->eco_kind = 2u; sb->attn_x = jx; sb->attn_y = jy;
                            /* Position cleanly beside Moon Jellyfish so bamboo net swoop hits the sweet spot! */
                            float pref = (jx <= 198.0f)
                                       ? rw_clampf(jx + 56.0f, sb_lo, 236.0f)
                                       : rw_clampf(jx - 56.0f, sb_lo, 208.0f);
                            sb->target_x = rw_clampf(pref, sb_lo, 238.0f);
                            if (pk->eco_kind != 2u) pet_emit_thought(pt, RW_TH_SB_DOTS, 14u, RW_TH_SB_JELLY, 44u, false);
                        } else if (has_crab && crx >= 132.0f) {
                            sb->eco_kind = 4u; sb->attn_x = crx; sb->attn_y = cry;
                            sb->target_x = rw_clampf(crx + (sb->x < crx ? -22.0f : 22.0f), sb_lo, 242.0f);
                            pet_emit_thought(pt, RW_TH_SB_DOTS, 14u, RW_TH_SB_EYES, 36u, false);
                        } else if (has_shrimp && srx >= 130.0f) {
                            sb->eco_kind = 5u; sb->attn_x = srx; sb->attn_y = sry;
                            sb->target_x = rw_clampf(srx + (sb->x < srx ? -22.0f : 22.0f), sb_lo, 242.0f);
                            pet_emit_thought(pt, RW_TH_SB_DOTS, 14u, RW_TH_SB_EYES, 36u, false);
                        } else if (has_seahorse && shx >= 126.0f) {
                            sb->eco_kind = 3u; sb->attn_x = shx; sb->attn_y = shy;
                            sb->target_x = rw_clampf(shx + 28.0f, sb_lo, 242.0f);
                            pet_emit_thought(pt, RW_TH_SB_DOTS, 14u, RW_TH_SB_EYES, 36u, false);
                        } else {
                            sb->eco_kind = 6u; sb->attn_x = fsx; sb->attn_y = fsy;
                            sb->target_x = rw_clampf(fsx, sb_lo, 242.0f);
                            pet_emit_thought(pt, RW_TH_SB_DOTS, 12u, RW_TH_SB_EYES, 36u, false);
                        }
                        sb->attn_mode = ATTN_WORLD;
                        sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.16f; sb->tgt_pupil_sc = 1.11f;
                        pt->stat_eye_leads++;
                    } else if (next_act == ACT_SCHEME) {
                        /* SpongeBob Signature Joyful Mini-Show: stroll to center stage & shine! */
                        sb->state = PET_SOCIAL;
                        sb->beat_dur = 10u;
                        sb->social_sub = (uint8_t)pet_range(pt, 0, 2); /* 0=cheer hop, 1=animated explain, 2=happy applause */
                        float spot = pet_randf(pt, sb_lo + 4.0f, rw_maxf(sb_lo + 14.0f, 224.0f));
                        if (rw_fabsf(spot - sb->x) < 18.0f) {
                            spot = (sb->x > 0.5f * (sb_lo + 236.0f)) ? (sb_lo + 6.0f) : 230.0f;
                        }
                        sb->target_x = rw_clampf(spot, sb_lo, 242.0f);
                        sb->attn_mode = ATTN_WORLD; sb->attn_x = sb->target_x; sb->attn_y = 136.0f;
                        sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.28f; sb->tgt_pupil_sc = 1.09f;
                        pet_emit_thought(pt, RW_TH_SB_DOTS, 12u,
                                         (sb->social_sub == 0u) ? RW_TH_SB_NOTE
                                         : (sb->social_sub == 1u) ? RW_TH_SB_BUBBLE : RW_TH_SB_HEART, 40u, false);
                        pt->stat_eye_leads++;
                    } else if (next_act == ACT_BUDDY_CHAT) {
                        sb->state = PET_FOLLOW;
                        sb->beat_dur = 10u;
                        sb->attn_mode = ATTN_PARTNER;
                        sb->target_x = rw_clampf(pk->x + 108.0f, sb_lo, 236.0f);
                        sb->social_sub = (uint8_t)pet_range(pt, 0, 2);
                        sb->tgt_lid_bot = 0.26f;
                        pt->social_cd = 144u;
                        pet_emit_thought(pt, RW_TH_SB_DOTS, 14u, RW_TH_SB_FRIEND, 36u, false);
                        pt->stat_eye_leads++;
                    } else if (next_act == ACT_SULK_RECOVER) {
                        sb->state = PET_SOCIAL;
                        sb->beat_dur = 10u;
                        sb->social_sub = 1u; /* Walk closer & warmly offer comfort to heal grudge! */
                        sb->attn_mode = ATTN_PARTNER;
                        sb->target_x = rw_clampf(pk->x + 106.0f, sb_lo, 234.0f);
                        sb->tgt_lid_top = 0.10f; sb->tgt_lid_bot = 0.22f;
                        pt->stat_eye_leads++;
                    } else { /* ACT_STROLL */
                        sb->state = PET_STROLL;
                        sb->beat_dur = 10u;
                        float nx = pet_randf(pt, sb_lo, 246.0f);
                        if (rw_fabsf(nx - sb->x) < 26.0f) {
                            nx = (sb->x > 0.5f * (sb_lo + 246.0f)) ? sb_lo : 246.0f;
                        }
                        sb->target_x = rw_clampf(nx, sb_lo, 246.0f);
                        sb->attn_mode = ATTN_WORLD; sb->attn_x = sb->target_x; sb->attn_y = 148.0f;
                        sb->tgt_lid_top = 0.0f; sb->tgt_lid_bot = 0.12f;
                        pt->stat_eye_leads++;
                    }
                    }
                }
            }

        /* --- B. 4-Beat Execution for Active SpongeBob Action --- */
        } else if (sb->beat == BEAT_NOTICE) {
            if (sb->beat_age >= sb->beat_dur) {
                sb->beat = BEAT_ANTICIPATE;
                sb->beat_age = 0u;
                sb->beat_dur = 6u;
                pet_trigger_blink(sb, false, pt);
                if (sb->action == ACT_STROLL || sb->action == ACT_ECO_GAZE ||
                    sb->action == ACT_BUBBLE_PLAY || sb->action == ACT_SCHEME ||
                    sb->action == ACT_BUDDY_CHAT || sb->action == ACT_SULK_RECOVER) {
                    float dx = sb->target_x - sb->x;
                    if (rw_fabsf(dx) > 6.0f) {
                        int8_t dir = (dx > 0.0f) ? 1 : -1;
                        pet_request_face(sb, dir, sb->state, pt);
                    } else if ((sb->action == ACT_BUDDY_CHAT || sb->action == ACT_SULK_RECOVER) && sb->face > 0) {
                        pet_request_face(sb, -1, sb->state, pt);
                    }
                }
            }
        } else if (sb->beat == BEAT_ANTICIPATE) {
            if (sb->beat_age >= sb->beat_dur) {
                sb->beat = BEAT_EXECUTE;
                sb->beat_age = 0u;
                if (sb->action == ACT_VIEWER_PEEK) {
                    sb->beat_dur = (uint16_t)pet_range(pt, 46, 62);
                    sb->tgt_lid_bot = 0.36f;
                    pet_trigger_blink(sb, true, pt);
                } else if (sb->action == ACT_ECO_GAZE || sb->action == ACT_BUBBLE_PLAY) {
                    sb->beat_dur = 108u;
                } else {
                    sb->beat_dur = 104u;
                }
            }
        } else if (sb->beat == BEAT_EXECUTE) {
            if (sb->action == ACT_VIEWER_PEEK) {
                sb->attn_mode = ATTN_VIEWER;
                if (sb->beat_age == 18u && sb->clip == PCLIP_NONE) {
                    if (sb->social_sub == 0u) {
                        sb->clip = SCLIP_GREET; sb->clip_tick = 0u; /* Big cheerful wave right at viewer (L or R)! */
                    } else {
                        sb->clip = SCLIP_NOD; sb->clip_tick = 0u;
                    }
                }
                if (sb->beat_age >= sb->beat_dur && sb->clip == PCLIP_NONE) {
                    sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 15u;
                }
            } else if (sb->action == ACT_STROLL) {
                float dest = rw_clampf(sb->target_x, sb_lo, 246.0f);
                float dx = dest - sb->x;
                if (rw_fabsf(dx) <= 2.5f || sb->beat_age >= sb->beat_dur) {
                    sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 16u;
                    /* Stay naturally facing right ~67% of the time after strolling right! */
                    if (sb->face > 0 && pet_range(pt, 0, 2) == 0) {
                        pet_request_face(sb, -1, PET_DRIFT, pt);
                    } else if (pet_range(pt, 0, 2) == 0 && sb->clip == PCLIP_NONE) {
                        sb->clip = SCLIP_NOD; sb->clip_tick = 0u; /* Cheerful arrival nod! */
                    }
                } else {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (sb->face != dir) pet_request_face(sb, dir, PET_STROLL, pt);
                    else {
                        pet_drive_walk(sb, dir, 1.08f, rw_fabsf(dx), true, false);
                    }
                }
            } else if (sb->action == ACT_BUBBLE_PLAY || sb->action == ACT_ECO_GAZE) {
                float ex = (sb->eco_kind == 2u && has_jelly) ? jx
                         : (sb->eco_kind == 3u && has_seahorse) ? shx
                         : (sb->eco_kind == 4u && has_crab) ? crx
                         : (sb->eco_kind == 5u && has_shrimp) ? srx
                         : (sb->eco_kind == 6u && has_school) ? fsx
                         : (sb->eco_kind == 8u) ? 256.0f
                         : (sb->eco_kind == 9u) ? ((sb->social_sub == 0u) ? pk->x : 262.0f)
                         : (sb->eco_kind == 1u && has_sb_bub) ? sbx : sb->target_x;
                float ey = (sb->eco_kind == 2u && has_jelly) ? jy
                         : (sb->eco_kind == 3u && has_seahorse) ? shy
                         : (sb->eco_kind == 4u && has_crab) ? cry
                         : (sb->eco_kind == 5u && has_shrimp) ? sry
                         : (sb->eco_kind == 6u && has_school) ? fsy
                         : (sb->eco_kind == 8u) ? (has_spore ? 88.0f : 196.0f)
                         : (sb->eco_kind == 9u) ? (has_soap ? soap_y : 148.0f)
                         : (sb->eco_kind == 1u && has_sb_bub) ? sby : 112.0f;
                sb->attn_mode = ATTN_WORLD; sb->attn_x = ex; sb->attn_y = ey;
                float dest = rw_clampf(sb->target_x, sb_lo, 244.0f);
                float dx = dest - sb->x;
                if (sb->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && sb->beat_age < 46u) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (sb->face != dir) pet_request_face(sb, dir, sb->state, pt);
                    else {
                        pet_drive_walk(sb, dir, 1.08f, rw_fabsf(dx), true, false);
                    }
                } else if (sb->clip == PCLIP_NONE && sb->beat_age < 78u) {
                    int8_t look_dir = (sb->eco_kind == 8u) ? 1
                                    : (sb->eco_kind == 9u) ? ((sb->social_sub == 0u || sb->x > 240.0f) ? -1 : 1)
                                    : (rw_fabsf(ex - sb->x) > 10.0f) ? ((ex >= sb->x) ? 1 : -1) : sb->face;
                    if (sb->face != look_dir) {
                        pet_request_face(sb, look_dir, sb->state, pt);
                    } else {
                        if (sb->eco_kind == 9u) {
                            /* Pull out classic pink bubble wand & blow shimmering soap bubbles! */
                            pet_start_sb_blow(pt);
                        } else if (sb->eco_kind == 2u) {
                            /* 1.4.8 Dir A1: Pull out Bamboo-Handle Pink Jellyfish Net & leap toward Moon Jellyfish! */
                            bool net_room = !(sb->face > 0 && sb->x > 212.0f);
                            if (net_room && (sb->social_sub <= 1u || pt->stat_jelly_nets == 0u)) {
                                sb->clip = SCLIP_JELLY;
                                pt->stat_jelly_nets++;
                            } else {
                                sb->clip = (sb->social_sub == 2u) ? SCLIP_INVITE : SCLIP_APPLAUSE;
                            }
                            sb->clip_tick = 0u;
                            if (pk->action == ACT_REST && pk->nap_stage == 0u) {
                                pk->attn_mode = ATTN_WORLD; pk->attn_x = jx; pk->attn_y = jy;
                            }
                        } else if (sb->eco_kind == 6u) {
                            sb->clip = (sb->social_sub == 0u) ? SCLIP_GREET : SCLIP_APPLAUSE;
                            sb->clip_tick = 0u;
                        } else if (sb->eco_kind == 8u) {
                            /* Brush Right Seagrass & Coral Bush -> bend blades & release glowing spores! */
                            sb->clip = (sb->social_sub == 0u) ? SCLIP_PUZZLED
                                     : (sb->social_sub == 1u) ? SCLIP_EXPLAIN : SCLIP_GREET;
                            sb->clip_tick = 0u;
                        } else if (sb->eco_kind == 1u) {
                            /* Playful Bubble Chaser: clap, happy hop, or puzzled when bubble pops! */
                            sb->clip = (sb->social_sub == 0u) ? SCLIP_APPLAUSE
                                     : (sb->social_sub == 1u && sb->d_energy > 0.45f) ? SCLIP_CHEER
                                     : SCLIP_PUZZLED;
                            sb->clip_tick = 0u;
                        } else {
                            /* Curious Crab / Shrimp / Seahorse Inspector (faces right when creature is right!) */
                            sb->clip = (sb->social_sub == 0u) ? SCLIP_PUZZLED
                                     : (sb->social_sub == 1u) ? SCLIP_EXPLAIN : SCLIP_APPLAUSE;
                            sb->clip_tick = 0u;
                        }
                        sb->beat_age = 80u; /* Settle naturally right after clip ends */
                    }
                } else if (sb->clip == PCLIP_NONE) {
                    sb->d_curiosity = 0.14f;
                    sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 16u;
                }
                if (sb->eco_kind == 8u && sb->clip != PCLIP_NONE && sb->clip_tick == 12u) {
                    wfx->grass_vel_r += 4.6f;
                    pet_spawn_spores(pt, 246.0f, 200.0f, 4);
                    wfx->spore_cd_r = 140u;
                }
            } else if (sb->action == ACT_SCHEME) {
                /* SpongeBob Spontaneous Joyful Mini-Show on center-right reef (L or R)! */
                float dest = rw_clampf(sb->target_x, sb_lo, 242.0f);
                float dx = dest - sb->x;
                if (sb->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && sb->beat_age < 44u) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (sb->face != dir) pet_request_face(sb, dir, PET_STROLL, pt);
                    else {
                        pet_drive_walk(sb, dir, 1.08f, rw_fabsf(dx), true, false);
                    }
                } else if (sb->clip == PCLIP_NONE && sb->beat_age < 72u) {
                    sb->state = PET_SOCIAL;
                    sb->clip = (sb->social_sub == 0u) ? SCLIP_CHEER
                             : (sb->social_sub == 1u) ? SCLIP_EXPLAIN : SCLIP_APPLAUSE;
                    sb->clip_tick = 0u;
                    /* Plankton notices SpongeBob's joyful antics with amused curiosity! */
                    if (pk->action == ACT_REST) {
                        pk->attn_mode = ATTN_PARTNER;
                        pk->tgt_brow_asym = 0.72f;
                    }
                    sb->beat_age = 74u;
                } else if (sb->clip == PCLIP_NONE) {
                    sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 16u;
                }
            } else if (sb->action == ACT_SULK_RECOVER) {
                if (sb->social_sub == 0u) {
                    if (sb->beat_age == 1u && sb->clip == PCLIP_NONE) {
                        sb->clip = SCLIP_PUZZLED; sb->clip_tick = 0u;
                        pet_emit_thought(pt, RW_TH_SB_QUESTION, 32u, 0u, 0u, true);
                    }
                    if (sb->beat_age >= 36u && sb->clip == PCLIP_NONE) {
                        sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 16u;
                    }
                } else {
                    float dest = rw_clampf(sb->target_x, sb_lo, 236.0f);
                    float dx = dest - sb->x;
                    if (sb->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && sb->beat_age < 42u) {
                        int8_t dir = (dx > 0.0f) ? 1 : -1;
                        if (sb->face != dir) pet_request_face(sb, dir, PET_SOCIAL, pt);
                        else { pet_drive_walk(sb, dir, 1.04f, rw_fabsf(dx), true, false); }
                    } else if (sb->clip == PCLIP_NONE && sb->beat_age < 66u) {
                        if (sb->face > 0) pet_request_face(sb, -1, PET_SOCIAL, pt);
                        else {
                            sb->clip = SCLIP_OFFER; sb->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_SB_HEART, 36u, 0u, 0u, true);
                            pk->d_grudge_warm *= 0.25f;
                            if (pk->action == ACT_REST && pk->clip == PCLIP_NONE) {
                                pk->clip = PCLIP_SHY; pk->clip_tick = 0u;
                            }
                            sb->beat_age = 68u;
                        }
                    } else if (sb->clip == PCLIP_NONE) {
                        sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 18u;
                    }
                }
            } else if (sb->action == ACT_BUDDY_CHAT) {
                float dest = rw_clampf(sb->target_x, sb_lo, 236.0f);
                float dx = dest - sb->x;
                if (sb->clip == PCLIP_NONE && rw_fabsf(dx) > 5.0f && sb->beat_age < 42u) {
                    int8_t dir = (dx > 0.0f) ? 1 : -1;
                    if (sb->face != dir) pet_request_face(sb, dir, PET_FOLLOW, pt);
                    else { pet_drive_walk(sb, dir, 1.05f, rw_fabsf(dx), true, false); }
                } else if (sb->clip == PCLIP_NONE && sb->beat_age < 66u) {
                    if (sb->face > 0) {
                        pet_request_face(sb, -1, PET_SOCIAL, pt);
                    } else {
                        sb->state = PET_SOCIAL;
                        if (sb->social_sub == 0u) {
                            sb->clip = SCLIP_INVITE; sb->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_SB_FRIEND, 34u, 0u, 0u, false);
                        } else if (sb->social_sub == 1u) {
                            sb->clip = SCLIP_GREET; sb->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_SB_NOTE, 28u, 0u, 0u, false);
                        } else {
                            sb->clip = SCLIP_EXPLAIN; sb->clip_tick = 0u;
                            pet_emit_thought(pt, RW_TH_SB_BUBBLE, 32u, 0u, 0u, false);
                        }
                        if (pk->action == ACT_REST && pk->clip == PCLIP_NONE && pk->d_grudge_warm < 0.25f) {
                            pk->attn_mode = ATTN_PARTNER;
                            pk->clip = (sb->social_sub <= 1u) ? PCLIP_BOW : PCLIP_PEER;
                            pk->clip_tick = 0u;
                        }
                        sb->beat_age = 68u;
                    }
                } else if (sb->clip == PCLIP_NONE) {
                    sb->d_scheme_soc = 0.14f;
                    sb->beat = BEAT_SETTLE; sb->beat_age = 0u; sb->beat_dur = 16u;
                }
            }
        } else { /* BEAT_SETTLE */
            if (sb->beat_age == 1u) pet_trigger_blink(sb, false, pt);
            pet_apply_sb_mood(sb, pk, t_sec);
            if (sb->beat_age >= sb->beat_dur && sb->clip == PCLIP_NONE) {
                pet_record_hab(sb, sb->action);
                sb->action = ACT_REST;
                sb->state = PET_DRIFT;
                sb->beat = BEAT_EXECUTE;
                sb->state_age = 0u;
                sb->state_timer = (uint16_t)pet_range(pt, 34, 62); /* Lively 1.4..2.6s rest with micro-fidgets! */
            }
        }
    }

    /* =====================================================================
     * 5. UPDATE SEAGRASS CONTACT SPRING-DAMPER & LIVE EXPRESSION CONTROLLERS
     * ===================================================================== */
    if (pk->vx != 0.0f && pk->x < 78.0f) {
        float prox = rw_clampf((78.0f - pk->x) * (1.0f / 26.0f), 0.0f, 1.25f);
        wfx->grass_vel_l += pk->vx * 0.92f * prox;
        if (pk->x < 64.0f && wfx->spore_cd_l == 0u) {
            pet_spawn_spores(pt, 48.0f, 210.0f, 3);
            wfx->spore_cd_l = 140u;
        }
    }
    if (pt->sb_presence != SB_AWAY && sb->vx != 0.0f && sb->x > 226.0f && sb->x < 284.0f) {
        float prox = rw_clampf((sb->x - 226.0f) * (1.0f / 28.0f), 0.0f, 1.25f);
        wfx->grass_vel_r += sb->vx * 0.88f * prox;
        if (sb->x > 238.0f && sb->x < 268.0f && wfx->spore_cd_r == 0u) {
            pet_spawn_spores(pt, 248.0f, 204.0f, 3);
            wfx->spore_cd_r = 140u;
        }
    }
    wfx->grass_vel_l  = wfx->grass_vel_l * 0.82f - wfx->grass_bend_l * 0.14f;
    wfx->grass_bend_l = rw_clampf(wfx->grass_bend_l + wfx->grass_vel_l, -15.0f, 15.0f);
    wfx->grass_vel_r  = wfx->grass_vel_r * 0.82f - wfx->grass_bend_r * 0.14f;
    wfx->grass_bend_r = rw_clampf(wfx->grass_bend_r + wfx->grass_vel_r, -15.0f, 15.0f);

    pet_step_face(pt, pk, sb, true);
    pet_step_face(pt, sb, pk, false);

    /* =====================================================================
     * 6. RESOLVE 100% COHESIVE HAND-DRAWN SPRITE IDs, BLINKS, EXPRESSIONS & MIRRORING
     * ===================================================================== */
    /* Plankton sprite (zero procedural pixel surgery — 100% authentic AQD6 artwork!) */
    pk->is_breath = false;
    pk->sprite_flip = false;
    pk->face_rig_ok = true;
    if (pk->state == PET_TURN) {
        pk->loco_spd = 0.0f; pk->walk_tick = 0u; pk->walk_settle = 0u;
        pk->sprite_id = pet_pk_clip_frame(pk->clip, pk->face, pk->clip_tick, &pk->sprite_flip);
    } else if (pk->clip != PCLIP_NONE) {
        pk->loco_spd = 0.0f; pk->walk_tick = 0u; pk->walk_settle = 0u;
        pk->sprite_id = pet_pk_clip_frame(pk->clip, pk->face, pk->clip_tick, &pk->sprite_flip);
        if (++pk->clip_tick >= pet_pk_clip_len(pk->clip)) {
            pk->clip = PCLIP_NONE;
            pk->clip_tick = 0u;
        }
    } else if (pk->vx != 0.0f) {
        if (pk->use_tiptoe) {
            unsigned idx = pk->walk_tick++ % 34u;
            pk->sprite_id = (pk->face > 0) ? CLIP_PK_TIPTOE_R[idx] : CLIP_PK_TIPTOE_L[idx];
        } else {
            unsigned idx = pk->walk_tick++ % 28u;
            pk->sprite_id = (pk->face > 0) ? CLIP_PK_WALK_R[idx] : CLIP_PK_WALK_L[idx];
        }
    } else {
        pk->loco_spd *= 0.45f;
        unsigned per = pk->use_tiptoe ? 34u : 28u;
        unsigned idx = pk->walk_tick % per;
        if (pk->walk_tick > 0u && pk->walk_settle > 0u &&
            !pet_walk_frame_compact(true, pk->use_tiptoe, idx)) {
            /* Smoothly gather wide-stride legs onto compact passing contact pose! */
            pk->walk_settle--;
            pk->walk_tick += pk->use_tiptoe ? 3u : 2u;
            idx = pk->walk_tick % per;
            pk->sprite_id = pk->use_tiptoe
                ? ((pk->face > 0) ? CLIP_PK_TIPTOE_R[idx] : CLIP_PK_TIPTOE_L[idx])
                : ((pk->face > 0) ? CLIP_PK_WALK_R[idx]   : CLIP_PK_WALK_L[idx]);
        } else {
            pk->walk_tick = 0u;
            pk->walk_settle = 0u;
            const bool r = (pk->face > 0);
            if (pk->nap_stage == 2u) {
                pk->sprite_id = r ? 96u : 18u; /* Authentic hand-drawn peaceful closed-eye sleep */
            } else if (pk->nap_stage == 1u) {
                pk->sprite_id = (pk->nap_age < 9u) ? (r ? 93u : 15u) : (r ? 95u : 17u);
            } else if (pk->face_rig.blink >= 0.85f) {
                pk->sprite_id = r ? 96u : 18u; /* Authentic hand-drawn full closed blink */
            } else if (pk->face_rig.blink >= 0.65f) {
                pk->sprite_id = r ? 97u : 19u; /* Smooth 3/4 opening lid */
            } else if (pk->face_rig.blink >= 0.50f) {
                pk->sprite_id = r ? 94u : 16u; /* Fast closing half-lid */
            } else if (pk->face_rig.blink >= 0.30f) {
                pk->sprite_id = r ? 98u : 20u; /* Smooth 1/2 opening lid */
            } else if (pk->face_rig.blink >= 0.10f) {
                pk->sprite_id = r ? 100u : 22u;/* Final crisp lid settle */
            } else if (pk->face_rig.lid_top >= 0.68f) {
                pk->sprite_id = r ? 95u : 17u; /* Deep sleepy eyelid */
            } else if (pk->face_rig.lid_top >= 0.40f) {
                pk->sprite_id = r ? 93u : 15u; /* Cozy yawn / heavy half-lid */
            } else if (pk->face_rig.lid_top >= 0.20f || pk->d_grudge_warm > 0.30f) {
                pk->sprite_id = r ? 92u : 14u; /* Sly peek / brooding grudge half-lid */
            } else if (pk->face_rig.gy < -1.15f || pk->whistle_ticks > 0u) {
                pk->sprite_id = (pk->face_rig.gy < -2.15f)
                    ? (r ? 91u : 13u)          /* High upward gaze (jellyfish / musical note) */
                    : (r ? 90u : 12u);         /* Lifted-brow upward gaze */
            } else {
                pk->is_breath = rw_sinf(t_sec * 2.1f) > 0.22f;
                pk->sprite_id = r
                    ? (pk->is_breath ? CLIP_PK_BREATH_R : CLIP_PK_HOME_R)
                    : (pk->is_breath ? CLIP_PK_BREATH_L : CLIP_PK_HOME_L);
            }
        }
    }

    /* SpongeBob sprite (zero procedural pixel surgery — 100% authentic AQD6 artwork!) */
    sb->is_breath = false;
    sb->sprite_flip = false;
    if (pt->sb_presence == SB_AWAY) {
        sb->loco_spd = 0.0f; sb->walk_tick = 0u; sb->walk_settle = 0u;
        sb->sprite_id = CLIP_SB_HOME_L;
        sb->face_rig_ok = false;
    } else {
        sb->face_rig_ok = true;
        if (sb->state == PET_TURN) {
            sb->loco_spd = 0.0f; sb->walk_tick = 0u; sb->walk_settle = 0u;
            sb->sprite_id = pet_sb_clip_frame(sb->clip, sb->face, sb->clip_tick, &sb->sprite_flip);
        } else if (sb->clip != PCLIP_NONE) {
            sb->loco_spd = 0.0f; sb->walk_tick = 0u; sb->walk_settle = 0u;
            if (sb->clip_tick == 0u && sb->face > 0) pt->stat_sb_right_acts++;
            sb->sprite_id = pet_sb_clip_frame(sb->clip, sb->face, sb->clip_tick, &sb->sprite_flip);
            if (++sb->clip_tick >= pet_sb_clip_len(sb->clip)) {
                sb->clip = PCLIP_NONE;
                sb->clip_tick = 0u;
            }
        } else if (sb->vx != 0.0f) {
            unsigned idx = sb->walk_tick++ % 20u;
            sb->sprite_id = (sb->face > 0) ? CLIP_SB_WALK_R[idx] : CLIP_SB_WALK_L[idx];
        } else {
            sb->loco_spd *= 0.45f;
            unsigned idx = sb->walk_tick % 20u;
            if (sb->walk_tick > 0u && sb->walk_settle > 0u &&
                !pet_walk_frame_compact(false, false, idx)) {
                /* Smoothly gather wide-split walk stride onto compact upright passing pose! */
                sb->walk_settle--;
                sb->walk_tick += 2u;
                idx = sb->walk_tick % 20u;
                sb->sprite_id = (sb->face > 0) ? CLIP_SB_WALK_R[idx] : CLIP_SB_WALK_L[idx];
            } else {
                sb->walk_tick = 0u;
                sb->walk_settle = 0u;
                const bool r = (sb->face > 0);
                if (sb->nap_stage == 2u) {
                    sb->sprite_id = r ? CLIP_SB_BLINK_R : CLIP_SB_BLINK_L;
                } else if (sb->nap_stage == 1u) {
                    sb->sprite_id = r ? CLIP_SB_HALF_R : CLIP_SB_HALF_L;
                } else if (sb->face_rig.blink >= 0.70f) {
                    sb->sprite_id = r ? CLIP_SB_BLINK_R : CLIP_SB_BLINK_L;
                } else if (sb->face_rig.blink >= 0.10f) {
                    sb->sprite_id = r ? CLIP_SB_HALF_R : CLIP_SB_HALF_L;
                } else if (sb->face_rig.lid_top >= 0.52f) {
                    sb->sprite_id = r ? CLIP_SB_BLINK_R : CLIP_SB_BLINK_L;
                } else if (sb->face_rig.lid_top >= 0.18f || sb->yawn_ticks > 0u) {
                    sb->sprite_id = r ? CLIP_SB_HALF_R : CLIP_SB_HALF_L;
                } else if (sb->face_rig.mouth_mode == RW_MOUTH_WHISTLE ||
                           sb->face_rig.lid_bot >= 0.25f ||
                           (pt->bgm_on && ((pt->step_count / 30u) % 3u == 0u))) {
                    /* Authentic hand-drawn ^ ^ happy arched smiling eyes! */
                    sb->sprite_id = r ? CLIP_SB_SMILE_R : CLIP_SB_SMILE_L;
                } else if (sb->face_rig.gy < -0.95f) {
                    sb->sprite_id = r ? CLIP_SB_UP_R : CLIP_SB_UP_L;
                } else if ((!r && sb->face_rig.gx < -0.75f) || (r && sb->face_rig.gx > 0.75f)) {
                    sb->sprite_id = CLIP_SB_LEFT_L;
                    sb->sprite_flip = r;
                } else {
                    sb->is_breath = rw_sinf(t_sec * 1.65f + 1.8f) > 0.18f;
                    sb->sprite_id = r
                        ? (sb->is_breath ? CLIP_SB_BREATH_R : CLIP_SB_HOME_R)
                        : (sb->is_breath ? CLIP_SB_BREATH_L : CLIP_SB_HOME_L);
                }
            }
        }
    }
}
