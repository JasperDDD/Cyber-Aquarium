// Exercise the AQD4 6-layer 11-track player: dark warm-up, bold 0x3bd3 palette,
// real-time foot dust, context-aware Solo (Track 9) & Duo (Track 10) feeding interrupts,
// fixed view, resume, and cycle wrap.
#include "../../apps/tank/main/reef_scan.h"
#include "../../apps/tank/main/display_check.h"
#include "../../components/device/include/tank_assets.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint16_t screen[480 * 480], compare[480 * 480];
static uint8_t idx_buf[480 * 480];
static ReefScan packed, packed_idx;

static void check_clock(unsigned period) {
    ReefClock clock = {0};
    const uint64_t epoch = UINT64_C(4294967100000);
    uint32_t tick = 0;
    assert(!reef_due(&clock, epoch - 1, false, period, &tick));
    unsigned frames = 0;
    for (uint64_t dt = 0; dt < 60000000; dt += 3000) {
        if (reef_due(&clock, epoch + dt, true, period, &tick)) {
            assert(tick == frames && tick == dt * 24 / 1000000);
            ++frames;
        }
    }
    assert(frames == 60 * 24);
    assert(!reef_due(&clock, epoch + 60000000, false, period, &tick));
    assert(reef_due(&clock, epoch + 100000000, true, period, &tick) && tick == frames);
    assert(!reef_due(&clock, epoch + 100041666, true, period, &tick));
    assert(reef_due(&clock, epoch + 100041667, true, period, &tick) && tick == frames + 1);
    assert(reef_due(&clock, epoch + 100250000, true, period, &tick) && tick == frames + 6);
    assert(!reef_due(&clock, epoch + 100250000, true, period, &tick));
    clock = (ReefClock){0};
    for (unsigned j = 0; j <= period; j++) {
        uint64_t dt = ((uint64_t)j * 1000000 + 23) / 24;
        assert(reef_due(&clock, epoch + dt, true, period, &tick) && tick == j % period);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *f = fopen(argv[1], "rb");
    assert(f && fseek(f, 0, SEEK_END) == 0);
    long size = ftell(f);
    _Static_assert((unsigned)AQD_MAX_BYTES == ASSET_CAPACITY, "decoder and pool sizes differ");
    assert(size > 0 && size <= ASSET_CAPACITY);
    rewind(f);
    uint8_t *data = malloc(size);
    assert(data && fread(data, 1, size, f) == (size_t)size);
    fclose(f);
    ReefPlayer invalid = {0};
    const uint8_t orig_ver = data[3];
    assert((!memcmp(data, "AQD4", 4) || !memcmp(data, "AQD5", 4) || !memcmp(data, "AQD6", 4)) && data[8] == REEF_FPS);
    data[8] = 20;
    assert(!reef_init(&invalid, data, size));
    data[8] = REEF_FPS;
    data[3] = '2';
    assert(!reef_init(&invalid, data, size));
    data[3] = orig_ver;
    for (unsigned lens = 50; lens <= 80; lens += 10) {
        ReefPlayer p = {0};
        assert(!reef_init(&p, data, size - 1));
        assert(reef_init(&p, data, size));
        assert(p.cycle == 487869 && p.tracks == 11 && p.loop_tracks == 9 &&
               p.feed_track == 9 && p.feed_duo_track == 10);
        if (p.is_aqd6) {
            /* Exercise 1.4.0 Living Silhouette & Micro-Fidget Pet Engine across all 4 res */
            assert(p.pet_mode);
            reef_pet_seed(&p, 0x20261320u);
            float pk_lo = 999.0f, pk_hi = 0.0f;
            bool saw_thought = false, saw_blink = false, saw_gaze = false;
            bool saw_mouth = false, saw_ant = false;
            bool saw_away = false, saw_enter = false, saw_here = false, saw_leave = false;
            bool saw_grass_bend = false, saw_landmark_fx = false, saw_creature_react = false;
            bool saw_sb_blow_wand = false, saw_jelly_net = false, saw_holo_scheme = false, saw_nap_bubble = false;
            for (unsigned t = 0; t < 2040; t++) {
                if (t == 960) reef_trigger_tap(&p, 166, 148);
                if (t == 1128) reef_trigger_feed(&p);
                assert(reef_draw_idx(&p, idx_buf, lens, t, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
                if (p.pet.pk.x < pk_lo) pk_lo = p.pet.pk.x;
                if (p.pet.pk.x > pk_hi) pk_hi = p.pet.pk.x;
                if (p.pet.sb_presence == SB_AWAY) saw_away = true;
                if (p.pet.sb_presence == SB_ENTERING) saw_enter = true;
                if (p.pet.sb_presence == SB_HERE) {
                    saw_here = true;
                    assert(p.pet.sb.x - p.pet.pk.x >= 100.0f); /* Clean spacing while visiting */
                }
                if (p.pet.sb_presence == SB_LEAVING) {
                    saw_leave = true;
                    assert(!(p.pet.sb.vx > 0.01f && p.pet.sb.face < 0)); /* NEVER walk out backwards! */
                }
                assert(!(p.pet.pk.vx > 0.01f && p.pet.pk.face < 0) &&
                       !(p.pet.pk.vx < -0.01f && p.pet.pk.face > 0)); /* Zero moonwalking */
                assert(!(p.pet.sb.vx > 0.01f && p.pet.sb.face < 0) &&
                       !(p.pet.sb.vx < -0.01f && p.pet.sb.face > 0));
                if (p.pet.th_code != 0u) saw_thought = true;
                if (p.pet.pk.face_rig.blink > 0.5f || p.pet.sb.face_rig.blink > 0.5f) saw_blink = true;
                if (p.pet.pk.face_rig.gx > 1.2f || p.pet.pk.face_rig.gx < -1.2f) saw_gaze = true;
                if (p.pet.pk.face_rig.mouth_mode != RW_MOUTH_NEUTRAL ||
                    p.pet.sb.face_rig.mouth_mode != RW_MOUTH_NEUTRAL) saw_mouth = true;
                if (p.pet.pk.face_rig.ant_l > 0.45f || p.pet.pk.face_rig.ant_r > 0.45f) saw_ant = true;
                if (p.pet.wfx.grass_bend_l < -0.5f || p.pet.wfx.grass_bend_l > 0.5f ||
                    p.pet.wfx.grass_bend_r < -0.5f || p.pet.wfx.grass_bend_r > 0.5f) saw_grass_bend = true;
                if (p.pet.wfx.shell_burst_age > 0u || p.pet.wfx.spores[0].active) saw_landmark_fx = true;
                if (p.pet.wfx.crab_state > 0u || p.pet.wfx.shrimp_hop_age > 0u ||
                    p.pet.wfx.jelly_glow_age > 0u || p.pet.wfx.seahorse_glow_age > 0u ||
                    p.pet.wfx.school_scatter_age > 0u) saw_creature_react = true;
                if (p.pet.sb_presence == SB_HERE && p.pet.sb.clip == SCLIP_BLOW) saw_sb_blow_wand = true;
                if (p.pet.sb_presence == SB_HERE && p.pet.sb.clip == SCLIP_JELLY) saw_jelly_net = true;
                if (p.pet.pk.clip == PCLIP_SCHEME || p.pet.holo_burst_age > 0u) saw_holo_scheme = true;
                if (p.pet.pk.nap_stage == 2u || p.pet.sb.nap_stage == 2u) saw_nap_bubble = true;
            }
            assert(pk_hi - pk_lo >= 20.0f && saw_thought && saw_blink && saw_gaze && saw_mouth && saw_ant);
            assert(saw_away && saw_enter && saw_here && saw_leave);
            assert(saw_grass_bend && saw_landmark_fx && saw_creature_react && saw_sb_blow_wand && p.pet.stat_world_events >= 3u);
            assert(saw_jelly_net && saw_holo_scheme && saw_nap_bubble && p.pet.stat_naps >= 1u);
            assert(p.pet.stat_eye_leads >= 6u && p.pet.stat_viewer_peeks >= 1u &&
                   p.pet.stat_sb_visits >= 1u && p.pet.stat_sb_leaves >= 1u &&
                   p.pet.stat_fidgets >= 10u && p.pet.stat_soap_blown >= 3u);
            /* Exercise 1.4.5 Cohesive Hand-Drawn Expressions, Grounded Stride, Bidirectional Clips & BGM Groove! */
            reef_set_bgm_playing(&p, true);
            assert(p.bgm_on && p.pet.bgm_on);
            bool saw_pk_expr = false, saw_sb_smile = false;
            for (unsigned bt = 0; bt < 560u; bt++) {
                assert(reef_draw_idx(&p, idx_buf, lens, 2040u + bt, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
                uint16_t ps = p.pet.pk.sprite_id;
                if ((ps >= 12u && ps <= 22u) || (ps >= 90u && ps <= 100u)) saw_pk_expr = true;
                uint16_t ss = p.pet.sb.sprite_id;
                if (ss == CLIP_SB_SMILE_L || ss == CLIP_SB_SMILE_R) saw_sb_smile = true;
            }
            assert(saw_pk_expr && saw_sb_smile && p.pet.stat_bgm_grooves >= 3u && p.pet.stat_sb_right_acts >= 1u);
            reef_set_bgm_playing(&p, false);
            assert(!p.bgm_on && !p.pet.bgm_on);
            /* Exercise 1.4.3 Plan B Boot (64f), SW1 Hold-to-Stop Moon Cue, Shutdown (60f) & Wake Resume across all 4 resolutions */
            reef_start_boot_anim(&p);
            assert(reef_trans_mode(&p) == REEF_TRANS_BOOT);
            for (unsigned bf = 0; bf < REEF_BOOT_FRAMES; bf++) {
                assert(reef_draw_idx(&p, idx_buf, lens, 2600u + bf, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
            }
            assert(reef_trans_mode(&p) == REEF_TRANS_NONE);
            /* Exercise SW1 >= 2s hold cue -> seamless moon_pre_risen shutdown transition */
            reef_set_hold_cue(&p, true);
            for (unsigned hf = 0; hf < 12u; hf++) {
                assert(reef_draw_idx(&p, idx_buf, lens, 2670u + hf, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
            }
            reef_start_shutdown_anim(&p);
            assert(reef_trans_mode(&p) == REEF_TRANS_SHUTDOWN && !reef_shutdown_done(&p) && p.moon_pre_risen && !p.hold_cue);
            for (unsigned sf = 0; sf < REEF_SHUTDOWN_FRAMES; sf++) {
                assert(reef_draw_idx(&p, idx_buf, lens, 2684u + sf, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
            }
            assert(reef_shutdown_done(&p));
            /* Exercise wake resume after shutdown preview (must clear trans_mode without resetting pet!) */
            reef_wake_resume(&p);
            assert(reef_trans_mode(&p) == REEF_TRANS_NONE && !reef_shutdown_done(&p));
            /* Also exercise direct shutdown preview without prior hold cue (full moonrise) */
            reef_start_shutdown_anim(&p);
            assert(!p.moon_pre_risen);
            for (unsigned sf = 0; sf < REEF_SHUTDOWN_FRAMES; sf++) {
                assert(reef_draw_idx(&p, idx_buf, lens, 2750u + sf, NULL));
                assert(reef_pack_idx(&packed_idx, &p, idx_buf, true));
            }
            assert(reef_shutdown_done(&p));
            reef_wake_resume(&p);
            /* Verify bit-exact uint16_t vs uint8_t expansion in Live Pet Mode */
            assert(reef_draw(&p, screen, lens, 2810u, NULL));
            assert(reef_pack(&packed, &p, screen, false));
            assert(reef_draw_idx(&p, idx_buf, lens, 2810u, NULL));
            assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
            assert(packed.first[480] == packed_idx.first[480]);
            assert(memcmp(packed.spans, packed_idx.spans, packed.first[480] * sizeof(uint16_t)) == 0);
            /* Switch to scripted mode cleanly to verify all legacy seam contracts */
            assert(reef_init(&p, data, size));
            reef_set_pet_mode(&p, false);
        }
        const uint8_t *lptr = NULL; size_t llen = 0;
        assert(reef_layer_bytes(&p, 0, &lptr, &llen) && lptr && llen > 0);
        assert(reef_layer_bytes(&p, p.frames - 1, &lptr, &llen) && lptr && llen > 0);
        check_clock(p.cycle);
        assert(!reef_draw(&p, screen, lens, p.cycle, NULL));
        assert(!reef_draw(&p, screen, lens, REEF_HOLD, NULL));
        assert(reef_show(&p, compare, lens, 1, 0));
        for (unsigned i = 0; i < 3; i++) {
            assert(reef_draw(&p, screen, lens, 0, ""));
            assert(memcmp(screen, compare, sizeof(screen)) == 0);
        }
        // Include walk-in, walk-out, full and partial feed cues, track and cycle seams.
        const unsigned starts[] = {0, 72, 500, 720, 1128, 1261, 4859, 58118, p.cycle - 60};
        assert(reef_length(&p, p.feed_track)==235 && reef_length(&p,p.feed_duo_track)==235);
        for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; ++i) {
            unsigned start=starts[i];
            assert(reef_draw(&p,screen,lens,(start+p.cycle-1)%p.cycle,NULL));
            reef_trigger_feed(&p);
            assert(p.feed_pending);
            assert(reef_draw(&p,screen,lens,REEF_HOLD,"") && p.feed_pending);
            for (unsigned t = 0; t < 235; ++t) {
                const unsigned pos=(start+t)%p.cycle;
                assert(reef_draw(&p,screen,lens,pos,NULL));
                assert(p.cursor==pos && p.feeding && p.feed.at==start && p.action<p.loop_tracks);
                assert(reef_pack(&packed,&p,screen,false) && reef_pack(&packed,&p,screen,true));
                if (t==0 || t==234) {
                    assert(reef_show(&p,compare,lens,p.action,p.delay));
                    assert(!memcmp(screen,compare,sizeof(screen)));
                }
                if(t==64){
                    reef_trigger_feed(&p);
                    assert(!p.feed_pending);
                    assert(reef_draw(&p,compare,lens,REEF_HOLD,""));
                    assert(!memcmp(screen,compare,sizeof(screen)) && p.cursor==pos);
                }
            }
            assert(reef_draw(&p,screen,lens,(start+235)%p.cycle,NULL) && !p.feeding);
            assert(reef_show(&p,compare,lens,p.action,p.delay));
            assert(!memcmp(screen,compare,sizeof(screen)));
        }
        reef_trigger_feed(&p);
        assert(reef_draw(&p,screen,lens,1261,NULL));
        assert(reef_draw(&p,screen,lens,1261+118,NULL) && p.feed.at==1261);
        assert(reef_draw(&p,screen,lens,1261+240,NULL) && !p.feeding);
        assert(reef_draw(&p,screen,lens,721,NULL));
        assert(reef_draw(&p, screen, lens, 0, "AP 192.168.4.1:8080"));
        assert(p.cursor == 721);
        assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
        assert(reef_draw(&p, screen, lens, 0, ""));
        assert(reef_draw(&p, screen, lens, 0, NULL) && p.cursor == 0);

        // Verify circadian theme mapping, 3-theme palette distinctness, address caption readability, and tap-glass ripple!
        for (unsigned hr = 0; hr < 26; hr++) {
            unsigned th = reef_theme_for_hour(hr);
            assert(th <= 2);
            unsigned h = hr % 24;
            if (h >= 6 && h < 17) assert(th == 0);
            else if (h == 5 || (h >= 17 && h < 21)) assert(th == 2);
            else assert(th == 1);
        }
        assert(light_target_for_hour(12, 128, false) == 128);
        assert(light_target_for_hour(23, 128, false) == 64);
        assert(light_target_for_hour(23, 64, false) == LIGHT_NIGHT);
        assert(light_target_for_hour(12, 192, true) == LIGHT_NIGHT);
        for (unsigned th = 0; th < 4; th++) {
            reef_set_theme(&p, th);
            assert(p.theme == th);
            for (unsigned c = 0; c < 16; c++) {
                assert(p.color[c] != 0);
                for (unsigned d = c + 1; d < 16; d++) assert(p.color[c] != p.color[d]);
            }
            assert(reef_draw(&p, screen, lens, 1133, NULL));
            assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
            assert(reef_draw(&p, screen, lens, 0, "AP 192.168.4.1:8080"));
            assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
            // Verify non-bold reef_lines exact round-trip & bit-exact reef_draw_idx/reef_pack_idx equivalence
            assert(reef_draw(&p, screen, lens, 880, NULL));
            assert(reef_pack(&packed, &p, screen, false));
            assert(reef_draw_idx(&p, idx_buf, lens, 880, NULL));
            assert(reef_pack_idx(&packed_idx, &p, idx_buf, false));
            assert(packed.first[480] == packed_idx.first[480]);
            assert(memcmp(packed.first, packed_idx.first, sizeof(packed.first)) == 0);
            assert(memcmp(packed.spans, packed_idx.spans, packed.first[480] * sizeof(uint16_t)) == 0);
            assert(reef_pack(&packed, &p, screen, true) && reef_pack_idx(&packed_idx, &p, idx_buf, true));
            assert(packed.first[480] == packed_idx.first[480]);
            assert(memcmp(packed.spans, packed_idx.spans, packed.first[480] * sizeof(uint16_t)) == 0);
            assert(reef_pack(&packed, &p, screen, false));
            for (int y = 0; y < 480; y += 20) reef_lines(compare + y * 480, &packed, y, 20);
            assert(memcmp(screen, compare, sizeof(screen)) == 0);
            if (lens < 80) assert(screen[0] == 0 && screen[479] == 0 && screen[479 * 480] == 0);
        }
        reef_set_theme(&p, 99);
        assert(p.theme == 0 && memcmp(p.color, p.base_color, sizeof(p.color)) == 0);
        // Exercise zero-Flash tap-glass concentric ripple across its 24-frame lifecycle & auto-clear
        assert(reef_draw(&p, compare, lens, 100, NULL));
        reef_trigger_tap(&p, 150, 120);
        assert(p.tapping);
        assert(reef_draw(&p, screen, lens, 104, NULL) && p.tapping);
        assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
        assert(reef_draw(&p, screen, lens, 117, NULL) && p.tapping);
        assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
        assert(reef_draw(&p, screen, lens, 124, NULL) && !p.tapping);
        assert(reef_show(&p, compare, lens, p.action, p.delay));
        assert(memcmp(screen, compare, sizeof(screen)) == 0);
        // Exercise thought bubble toggle (ON/OFF) cleanly
        reef_set_thoughts(&p, false);
        assert(p.hide_thoughts && reef_draw(&p, screen, lens, 880, NULL));
        assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
        reef_set_thoughts(&p, true);
        assert(!p.hide_thoughts && reef_draw(&p, screen, lens, 880, NULL));
        assert(reef_pack(&packed, &p, screen, false) && reef_pack(&packed, &p, screen, true));
    }
    puts("PASS AQD4/AQD5/AQD6 11-track 6-layer 24 FPS: 50/60/70/480x480 native, 8-bit fast canvas, C vector world, occlusion, dust, Solo/Duo feed, 3 themes & tap reaction");
    free(data);
}
