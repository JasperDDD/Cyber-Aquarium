#include "aq.h"
#include "graphics.h"
#include "../../apps/tank/main/display_check.h"
#include "../../components/device/battery.h"
#include "../../components/device/include/tank_settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static void test_d395(void) {
    static uint16_t scene[480 * 480], want[480 * 480], got[480 * 480], bg[366 * 376];
    TankProjection projection = {.background = bg};
    FILE *file = fopen("components/graphics/art.bin", "rb");
    assert(file && fread((void *)art_data(), 1, 552960, file) == 552960);
    fclose(file);
    World world;
    world_init(&world, 831);
    for (int i = 0; i < 150; ++i) {
        if (i % 20 == 0) assert(world_reserve(&world, i * 17));
        world_step(&world, i * 17);
        int lens = (i / 25) % 2 ? 60 : 50;
        if (lens != projection.lens) {
            memset(got, 0, sizeof(got));
            memset(want, 0, sizeof(want));
        }
        render_tank(&world, scene);
        project_tank(scene, want, lens);
        render_projected_tank(&world, got, lens, &projection);
        assert(memcmp(want, got, sizeof(want)) == 0);
        uint16_t block[20 * 480];
        for (int y = 0; y < 480; y += 20) {
            memset(block, 0x55, sizeof(block));
            d395_lines(block, got, y, 20, projection.width, projection.height);
            assert(!memcmp(block, want + y * 480, sizeof(block)));
            d395_lines(block, NULL, y, 20, projection.width, projection.height);
            for (unsigned j = 0; j < 20 * 480; ++j) assert(block[j] == 0);
        }
    }
    assert(d395_phase(0) == D395_BARS && d395_phase(1999) == D395_BARS);
    assert(d395_phase(2000) == D395_STILL && d395_phase(5999) == D395_STILL);
    assert(d395_phase(6000) == D395_SCENE && d395_phase(19999) == D395_SCENE);
    assert(d395_phase(20000) == D395_OFF && d395_phase(UINT32_MAX) == D395_OFF);
    puts("PASS D395 150 projected frames, 3600 scan blocks and 3600 idle blocks at 50/60 mm");
}

static void test_light_sequence(void) {
    LightSequence s = {0};
    const uint32_t t = UINT32_MAX - 160;
    light_step(&s, t, UINT32_MAX - 1, true);
    light_step(&s, t + 50, UINT32_MAX, true);
    assert(!s.duty && s.requested);
    for (unsigned i = 0; i < 2; i++) {
        light_step(&s, t + 100 + 50*i, i, true);
        assert(s.duty == 64 * (i+1));
        light_step(&s, t + 101 + 50*i, i, true);
        assert(s.duty == 64 * (i+1)); // delayed timer callbacks cannot stack steps
    }
    for (unsigned i = 2; i <= 1200; i++) {
        light_step(&s, t + 100 + 50*i, i, true);
        assert(s.duty == 128);
    }
    // The normal scene is still bright after a full minute. No stale frame exemption.
    assert(s.duty == 128 && s.requested);
    light_step(&s, t + 60100 + 500, 1200, true);
    assert(!s.requested && !s.duty);
    light_step(&s, 30000, 420, true);
    light_step(&s, 30500, 420, true);
    assert(!s.requested && !s.duty);
    light_step(&s, 31000, 420, true);
    light_step(&s, 31100, 422, true);
    assert(s.duty == 64);
    light_step(&s, 31150, 423, false);
    assert(!s.requested && !s.duty);
    light_step(&s, 35000, 423, true);
    light_step(&s, 35100, 425, true);
    for (unsigned i = 50; i < 500; i += 50) {
        light_step(&s, 35100+i, 425, true);
        assert(s.requested && s.duty == 128);
    }
    light_step(&s, 35100+500, 425, true);
    assert(!s.duty && !s.requested);
    // Night mode (LIGHT_NIGHT = 32): wakes directly at 32 without brighter flash,
    // and smoothly ramps 32 -> 96 -> 128 -> 64 -> 32 without overshoot.
    light_control(&s, 40000, 500, true, false, LIGHT_NIGHT);
    light_control(&s, 40050, 502, true, false, LIGHT_NIGHT);
    assert(s.requested && s.duty == LIGHT_NIGHT);
    light_control(&s, 40100, 503, true, false, 128);
    assert(s.duty == 96);
    light_control(&s, 40150, 504, true, false, 128);
    assert(s.duty == 128);
    light_control(&s, 40200, 505, true, false, LIGHT_NIGHT);
    assert(s.duty == 64);
    light_control(&s, 40250, 506, true, false, LIGHT_NIGHT);
    assert(s.duty == LIGHT_NIGHT);
    // 1.4.1 Continuous 5%-100% backlight range (32..1024 full DC) smooth ramp & upper clamp
    light_control(&s, 40300, 507, true, false, 1200); // > LIGHT_MAX clamps cleanly to LIGHT_MAX (1024)
    assert(s.duty == LIGHT_NIGHT + 64);
    for (unsigned step = 2; step <= 17; step++) {
        light_control(&s, 40300 + 50 * (step - 1), 507 + step, true, false, 1200);
    }
    assert(s.duty == LIGHT_MAX);
    light_control(&s, 41250, 530, true, false, 512);
    assert(s.duty == LIGHT_MAX - 64);
    // 1.4.3 Perceptually smooth quadratic sleep fade-out & wake fade-in across brightness levels
    for (unsigned base = LIGHT_MIN; base <= LIGHT_MAX; base += 128) {
        unsigned prev_s = LIGHT_MAX + 1;
        for (unsigned k = 0; k <= SLEEP_FADE_STEPS + 2; k++) {
            unsigned v = light_sleep_fade_target(base, k);
            assert(v >= LIGHT_MIN && v <= base && v <= prev_s);
            prev_s = v;
        }
        assert(light_sleep_fade_target(base, SLEEP_FADE_STEPS) == LIGHT_MIN);
        unsigned prev_w = 0;
        for (unsigned k = 0; k <= WAKE_FADE_STEPS + 2; k++) {
            unsigned v = light_wake_fade_target(base, k);
            assert(v >= LIGHT_MIN && v <= base && v >= prev_w);
            prev_w = v;
        }
        assert(light_wake_fade_target(base, 0) == LIGHT_MIN);
        assert(light_wake_fade_target(base, WAKE_FADE_STEPS) == base);
    }
    puts("PASS fresh frames, PWM steps, night dim, 5%-100% slider ramp, sleep/wake fade, delayed callbacks, idle, stall and shutdown");
}

static void test_outputs(void) {
    TankSettings def = tank_defaults();
    assert(settings_valid(def));
    assert(light_limit_ms(def, false) == 0);
    assert(def.fixed == 0 && def.duty == 1024 && def.theme == 3 && def.bold == 0 &&
           def.thoughts == 1 && def.volume == 50 && def.unmuted == 50 && def.ap_auto == 1);
    /* Verify NVS schema=2 mutations: 5%-100% duty, 50/60/70/80 lens, theme 0..3, mute/unmute, AP auto */
    TankSettings cfg = def;
    assert(settings_change(&cfg, LIGHT_DUTY, 768) && cfg.duty == 768);
    assert(!settings_change(&cfg, LIGHT_DUTY, 16) && !settings_change(&cfg, LIGHT_DUTY, 2000));
    assert(settings_change(&cfg, WINDOW_70, 0) && cfg.lens == 70);
    assert(settings_change(&cfg, WINDOW_FULL, 0) && cfg.lens == 80);
    assert(settings_change(&cfg, THEME_CLASSIC, 0) && cfg.theme == 0);
    assert(settings_change(&cfg, THOUGHTS_OFF, 0) && cfg.thoughts == 0);
    assert(settings_change(&cfg, SPEAKER_VOLUME, 35) && cfg.volume == 35 && cfg.unmuted == 35);
    assert(settings_change(&cfg, TOGGLE_MUTE, 0) && cfg.volume == 0 && cfg.unmuted == 35);
    assert(settings_change(&cfg, TOGGLE_MUTE, 0) && cfg.volume == 35 && cfg.unmuted == 35);
    assert(settings_change(&cfg, AP_AUTO_OFF, 0) && cfg.ap_auto == 0);
    assert(settings_change(&cfg, AP_AUTO_ON, 0) && cfg.ap_auto == 1);
    assert(settings_change(&cfg, DISPLAY_DEFAULTS, 0) &&
           cfg.duty == 1024 && cfg.theme == 3 && cfg.lens == 0 && cfg.bold == 0 && cfg.thoughts == 1 &&
           cfg.volume == 35);
    /* Verify SW1 1/2/3/4-click collector & long-press hold suppression */
    ButtonClicks bc = {0};
    assert(collect_clicks(&bc, 1000, true, false) == 0);
    assert(collect_clicks(&bc, 1359, false, false) == 0);
    assert(collect_clicks(&bc, 1360, false, false) == 1);
    assert(collect_clicks(&bc, 2000, true, false) == 0);
    assert(collect_clicks(&bc, 2200, true, false) == 0);
    assert(collect_clicks(&bc, 2559, false, true) == 0); // held down suppresses early fire
    assert(collect_clicks(&bc, 2560, false, false) == 2);
    assert(collect_clicks(&bc, 3000, true, false) == 0);
    assert(collect_clicks(&bc, 3180, true, false) == 0);
    assert(collect_clicks(&bc, 3340, true, false) == 0);
    assert(collect_clicks(&bc, 3700, false, false) == 3);
    assert(collect_clicks(&bc, 4000, true, false) == 0);
    assert(collect_clicks(&bc, 4150, true, false) == 0);
    assert(collect_clicks(&bc, 4300, true, false) == 0);
    assert(collect_clicks(&bc, 4450, true, false) == 0);
    assert(collect_clicks(&bc, 4810, false, false) == 4);

    // Same decisions from SW1 and HTTP, including a mute while music is armed.
    assert(def.double_key == KEY_BGM_TOGGLE && def.triple_key == KEY_NEXT_TRACK);
    assert(music_action(BGM_TOGGLE, false, false, 35, false) == MUSIC_PLAY);
    assert(music_action(BGM_TOGGLE, true, true, 35, false) == MUSIC_PAUSE);
    assert(music_action(BGM_TOGGLE, true, false, 35, false) == MUSIC_PAUSE);
    assert(music_action(BGM_TOGGLE, false, true, 35, false) == MUSIC_PLAY);
    assert(music_action(BGM_NEXT, true, true, 35, false) == MUSIC_SKIP);
    assert(music_action(BGM_NEXT, false, false, 35, false) == MUSIC_PLAY);
    assert(music_action(BGM_ON, true, true, 35, false) == MUSIC_PLAY);
    assert(music_action(BGM_OFF, false, false, 35, false) == MUSIC_PAUSE);
    assert(settings_change(&cfg, TOGGLE_MUTE, 0) && cfg.volume == 0 && cfg.unmuted == 35);
    assert(music_action(BGM_TOGGLE, false, false, cfg.volume, false) == MUSIC_PLAY);
    assert(music_action(BGM_TOGGLE, true, false, cfg.volume, false) == MUSIC_PLAY);
    assert(music_action(BGM_NEXT, true, true, cfg.volume, false) == MUSIC_PLAY);
    assert(music_action(BGM_ON, false, false, cfg.volume, false) == MUSIC_PLAY);
    assert(music_action(BGM_TOGGLE, false, false, cfg.volume, true) == MUSIC_BLOCKED);
    assert(music_action(BGM_NEXT, true, true, 35, true) == MUSIC_BLOCKED);
    assert(music_action(BGM_OFF, true, false, 35, true) == MUSIC_PAUSE);
    assert(settings_change(&cfg, RESTORE_VOLUME, 0) && cfg.volume == 35);
    assert(settings_change(&cfg, RESTORE_VOLUME, 0) && cfg.volume == 35);
    puts("PASS SW1 and web music play/pause/next, independent mute, remembered volume and low-battery lockout");
    assert((TONE_SAMPLES+TONE_DRAIN)%160==0 && TONE_DRAIN>4*160);
    assert(volume_peak(0)==0 && volume_peak(TONE_SOFT)==512);
    assert(volume_peak(TONE_STANDARD)==2048 && volume_peak(TONE_HIGH)==4096);
    assert(volume_peak(100)==8192 && volume_peak(TONE_BOOST)==16384 && volume_peak(126)==0);
    for (unsigned level=0;level<=TONE_MAX;level++) {
        if (level) assert(volume_peak(level)>volume_peak(level-1));
        int peak[2]={0},cross[2]={0},steady[2]={0},previous=0;
        for (unsigned n=0;n<TONE_SAMPLES+TONE_DRAIN;n++) {
            int sample=preview_sample(n,level);
            unsigned note=n>=TONE_LEAD+TONE_NOTE+TONE_PAUSE;
            unsigned pos=n-TONE_LEAD-note*(TONE_NOTE+TONE_PAUSE);
            if (pos>=TONE_NOTE || pos==0 || pos==TONE_NOTE-1)assert(sample==0);
            if (sample>0 && previous<=0) {
                cross[note]++;
                if (pos>=160 && pos<TONE_NOTE-160)steady[note]++;
            }
            previous=sample;
            int magnitude=sample<0?-sample:sample;
            if (magnitude>peak[note])peak[note]=magnitude;
            assert(magnitude<=8192);
            assert(preview_sample(n,126)==0);
        }
        assert(peak[0]==(int)volume_peak(level) && peak[1]==peak[0]);
        // At 1-2% the ends of the 10 ms ramps round to zero.
        if (level) {
            assert(steady[0]==220 && steady[1]==330);
            assert(cross[0]==240-(level==1));
            assert(cross[1]==360-(level==1?2:level==2?1:0));
        }
        for (unsigned i=0;i<2880;i++) {
            int sample=splash_pcm(i);
            int scaled=volume_sample(sample,level);
            assert(scaled>=-8192 && scaled<=8192);
            if (!level) assert(scaled==0);
            if (level==TONE_STANDARD) assert(scaled==sample);
        }
    }
    assert(volume_sample(INT16_MIN,TONE_BOOST)==-16384 && volume_sample(INT16_MAX,TONE_BOOST)==16384);
    puts("PASS continuous display, 101 volume levels, dual tones, silence, splash and limits");
}
static void test_battery_warning(void) {
    // Cross a 32-bit clock rollover in the middle of the debounce period.
    BatteryMonitor b={0};
    uint32_t now=UINT32_MAX-11000;
    const BatteryBurst low={.cell_mv=3600};
    for (int i=0;i<5;i++) battery_record(&b,now+=1000,low);
    assert(b.status.warn_wait_s==15 && !b.status.warn_due);
    for (int i=0;i<14;i++) {
        battery_record(&b,now+=1000,low);
        assert(!b.status.warn_due);
    }
    assert(b.status.warn_wait_s==1);
    battery_record(&b,now+=1000,low);
    assert(b.status.warn_due && !b.status.warn_cooldown_s);
    // A muted or busy device declines the request. Do not count it.
    for (int i=0;i<20;i++) battery_record(&b,now+=1000,low);
    assert(b.status.warn_due && !b.cooling);
    battery_warning_started(&b,now);
    assert(!b.status.warn_due && b.status.warn_cooldown_s==120);
    for (int i=1;i<120;i++) {
        // Recovery, noise, then another sustained low during cooldown.
        BatteryBurst g=i<=10 ? (BatteryBurst){.cell_mv=3710} : low;
        if (i==50) g.error="noisy";
        battery_record(&b,now+=1000,g);
        assert(!b.status.warn_due && b.status.warn_cooldown_s==120u-(unsigned)i);
        if (i==10) assert(!b.status.low);
    }
    battery_record(&b,now+=1000,low);
    assert(b.status.warn_due && b.status.warn_cooldown_s==0);
    // A new voltage sample above the critical floor is required even if
    // the 5 s median still reads low. Critical shutdown must remain live.
    for (int i=0;i<27;i++) {
        battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=3240});
        assert(!b.status.warn_due && !b.timing_warning);
    }
    assert(battery_shutdown_due(b.status,now));
    b=(BatteryMonitor){0};
    for (int i=0;i<180;i++) {
        int mv=i%12<6 ? 3590 : 3630;
        battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=mv});
        assert(!b.status.warn_due);
    }
    for (int i=0;i<13;i++) battery_record(&b,now+=1000,low);
    battery_record(&b,now+=1000,(BatteryBurst){.error="noisy"});
    assert(!b.timing_warning && !b.status.warn_due);
    for (int i=0;i<16;i++) battery_record(&b,now+=1000,low);
    assert(!b.status.warn_due);
    battery_record(&b,now+=5000,low);
    assert(!b.status.warn_due && !b.timing_warning);
    // Cooldown across rollover, and no stale cue on a recent recovery.
    now=UINT32_MAX-50000;
    battery_warning_started(&b,now);
    for (int i=1;i<=121;i++) {
        BatteryBurst g=i>=100 ? (BatteryBurst){.cell_mv=3660} : low;
        battery_record(&b,now+=1000,g);
        assert(!b.status.warn_due);
    }
    assert(!b.cooling && b.status.low && !b.timing_warning);
    puts("PASS battery alarm debounce, mute/busy deferral, 2 minute cooldown, rebound, dropouts and shutdown");
}
static void test_battery_intervals(void) {
    // A 20 mV rebound must not suppress the initial cue or delay the next one.
    BatteryMonitor b={0};
    uint32_t now=UINT32_MAX-90000;
    unsigned count=0;
    for (unsigned i=1; i<=320; ++i) {
        int mv=i<=5 ? 3600 : i<=145 ? 3620 : i<=225 ? 3500 : 3580;
        battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=mv});
        if (b.status.warn_due) {
            const unsigned expected[]={20,140,200,320};
            assert(count<4 && i==expected[count++]);
            battery_warning_started(&b,now);
            assert(b.status.warn_cooldown_s==(mv==3500?60u:120u));
        }
    }
    assert(count==4);
    // A new dip is required after a rebound beyond the noise band.
    for (int i=0; i<130; ++i) battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=3621});
    assert(b.status.low && !b.timing_warning && !b.status.warn_due);
    for (int i=0; i<20; ++i) battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=3500});
    assert(b.status.warn_due && b.status.warn_interval_s==60);
    battery_record(&b,now+=1000,(BatteryBurst){.cell_mv=3300});
    assert(!b.status.warn_due && !b.timing_warning);
    puts("PASS battery reminders: 120/60 s, both transitions, noise band, critical suppression and clock wrap");
}

static void test_battery_display(void) {
    BatteryMonitor b={0};
    uint32_t now=UINT32_MAX-9000;
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3800);
    assert(b.status.estimate_mv==3800);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3700);
    assert(b.status.mv==3700 && b.status.estimate_mv>3770 && b.status.estimate_mv<3800);
    for (int i=0;i<100;i++) battery_sample(&b,now+=1000,3700);
    assert(b.status.estimate_mv==3700);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3800);
    assert(b.status.mv==3800 && b.status.estimate_mv>3700 && b.status.estimate_mv<3715);
    battery_sample(&b,now+=1000,-1);
    assert(!b.status.mv && !b.status.estimate_mv);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3800);
    assert(b.status.mv==3800 && b.status.estimate_mv<3730);
    for (int i=0;i<220;i++) battery_sample(&b,now+=1000,3800);
    assert(b.status.estimate_mv==3800);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3600);
    assert(b.status.low && battery_ota_blocked(b.status) && battery_percent(b.status.estimate_mv)<=10);
    for (int i=0;i<3;i++) battery_sample(&b,now+=1000,3500);
    assert(battery_percent(b.status.estimate_mv)<=5);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3300);
    assert(b.status.critical && !battery_percent(b.status.estimate_mv));
    now+=30000;
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,4100);
    assert(!b.status.low && b.status.estimate_mv==4100);
    puts("PASS battery display: load steps, rebound, invalid samples, protection limits and restart");
}

static void test_warning_wave(void) {
    assert(panel_allows_cue(true, 64, false, true, false));
    assert(panel_allows_cue(true, 0, false, false, true));
    assert(!panel_allows_cue(true, 65, false, true, false));
    assert(!panel_allows_cue(true, 64, true, true, false));
    assert(!panel_allows_cue(false, 64, false, true, false));
    assert(panel_allows_cue(false, 0, false, false, true));
    int crossings[2]={0}, peak=0, last=0;
    for (unsigned n=0;n<ALERT_SAMPLES+TONE_DRAIN;n++) {
        int sample=tone_sample(n,100,true);
        assert(sample==tone_sample(n,TONE_BOOST,true));
        assert(!tone_sample(n,0,true));
        if (n<TONE_LEAD || n>=ALERT_SAMPLES ||
            (n>=TONE_LEAD+ALERT_NOTE && n<TONE_LEAD+ALERT_NOTE+ALERT_PAUSE)) assert(!sample);
        unsigned second=n>=TONE_LEAD+ALERT_NOTE+ALERT_PAUSE;
        if (sample>0 && last<=0) crossings[second]++;
        if (sample>peak) peak=sample;
        last=sample;
    }
    assert(crossings[0]==180 && crossings[1]==120 && peak==8192);
    assert((ALERT_SAMPLES+TONE_DRAIN)%160==0);
    puts("PASS descending battery cue, 1.5/1 kHz, 120 ms notes, 100 ms pause, mute and no boost");
}
static void test_oversampling(void) {
    // Noisy but stationary input, two outliers per side. Exercise both
    // stages independently of the ESP-specific calibration conversion.
    BatteryMonitor b={0};
    for (unsigned k=1;k<=6;k++) {
        int pin[BAT_BURST];
        for (unsigned j=0;j<BAT_BURST;j++) {
            int raw[BAT_OVERSAMPLE]={2190,2310,2240,2270,2100,2320,2250,2260,
                                     2220,2300,2480,2410,2280,2230,2200,2050};
            int avg=battery_trimmed_mean(raw);
            assert(avg==2256 && raw[0]==2050 && raw[BAT_OVERSAMPLE-1]==2480);
            pin[j]=535+(int)((j+k)%7);
        }
        BatteryBurst g={.unfiltered_min=470,.unfiltered_max=604};
        battery_reduce(&g,pin);
        battery_record(&b,k*1000,g);
        assert(!g.error && g.pin_max-g.pin_min==6);
    }
    assert(b.status.mv>=4100 && b.status.mv<=4140 && b.status.valid==5);
    // Reject an intermittent open even if averaging would mask it.
    int stable[BAT_BURST];
    for (unsigned i=0;i<BAT_BURST;i++) stable[i]=537;
    BatteryBurst fault={.unfiltered_min=20,.unfiltered_max=562};
    battery_reduce(&fault,stable);
    battery_record(&b,7000,fault);
    assert(!b.status.mv && !b.status.critical && !strcmp(b.status.reason,"noisy"));
    puts("PASS trimmed mean, filtered voltage range, extreme transients");
}
static void test_bursts(void) {
    BatteryMonitor b={0};
    for (unsigned i=1;i<=6;i++) {
        int pin[BAT_BURST]={520,522,480,524,523,520,521,522,520,555,521,521};
        BatteryBurst g={0};
        battery_reduce(&g,pin);
        assert(!g.error && g.pin_min==480 && g.pin_max==555 && g.cluster_mv==4);
        assert(g.pin_mv==521 && g.cell_mv==3994);
        battery_record(&b,i*1000,g);
    }
    assert(b.status.mv==3994 && b.status.wide==6 && !b.status.rejected);
    int noise[BAT_BURST]={502,502,502,502,502,502,528,528,528,528,528,528};
    BatteryBurst g={0};
    battery_reduce(&g,noise);
    assert(g.error && !strcmp(g.error,"noisy"));
    battery_record(&b,7000,g);
    assert(!b.status.mv && b.status.valid==4 && b.status.rejected==1);
    int swing[BAT_BURST]={0,520,520,520,520,520,520,520,520,520,520,520};
    g=(BatteryBurst){0};
    battery_reduce(&g,swing);
    assert(g.error && !strcmp(g.error,"noisy") && g.cluster_mv==0);
    int high[BAT_BURST]={562,562,562,562,562,562,562,562,562,562,562,562};
    g=(BatteryBurst){0};
    battery_reduce(&g,high);
    assert(g.error && !strcmp(g.error,"range"));
    battery_record(&b,8000,g);
    assert(!b.status.mv && !b.status.critical);
    battery_record(&b,9000,(BatteryBurst){.error="read",.code=1});
    assert(!b.status.mv && !strcmp(b.status.reason,"read"));
    for(unsigned i=10;i<=14;i++)
        battery_record(&b,i*1000,(BatteryBurst){.cell_mv=3850});
    assert(b.status.mv==3850 && !strcmp(b.status.reason,"ok"));
    battery_record(&b,15000,(BatteryBurst){.cell_mv=4120});
    assert(!b.status.mv && !strcmp(b.status.reason,"swing"));
    puts("PASS battery bursts, isolated outliers, unstable input, ADC faults and recovery");
}
static void test_battery(void) {
    assert(battery_percent(3200)==0 && battery_percent(3600)==10);
    assert(battery_percent(3750)==40 && battery_percent(3800)==50);
    assert(battery_percent(3950)==75 && battery_percent(4200)==100);
    for (int v=2500; v<=4300; v++) {
        assert(battery_percent(v)<=100 && battery_percent(v)>=battery_percent(v-1));
    }
    BatteryMonitor b={0};
    uint32_t now=0;
    const int samples[]={3820,3811,3790,3800,3798};
    for (unsigned i=0; i<5; ++i) {
        battery_sample(&b,now+=1000,samples[i]);
        assert(battery_ota_blocked(b.status)==(i<4));
    }
    assert(b.status.mv==3800 && !b.status.low);
    battery_sample(&b,now+=1000,3680);
    assert(b.status.mv==3798 && !b.status.low);
    const int floating[]={0,4148,-1,61,4117,2323,3600,4350};
    for (unsigned i=0; i<80; ++i) {
        battery_sample(&b,now+=1000,floating[i%8]);
        assert(!b.status.mv && !b.status.low && !battery_shutdown_due(b.status,now));
    }
    assert(!battery_ota_blocked(b.status)); // stable external supply still required
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3600);
    assert(b.status.low && !b.status.critical && battery_ota_blocked(b.status));
    battery_sample(&b,now+=1000,-1);
    assert(!b.status.mv && b.status.low && battery_ota_blocked(b.status));
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3699);
    assert(b.status.low);
    for (int i=0;i<3;i++) battery_sample(&b,now+=1000,3700);
    assert(!b.status.low && !battery_ota_blocked(b.status));
    now=UINT32_MAX-14000;
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3300);
    assert(b.status.low && b.status.critical);
    for (int i=0;i<20;i++) {
        assert(!battery_shutdown_due(b.status,now));
        battery_sample(&b,now+=1000,3290);
    }
    assert(battery_shutdown_due(b.status,now));
    battery_sample(&b,now+=1000,3330);
    assert(!battery_shutdown_due(b.status,now));
    battery_sample(&b,now+=1000,3290);
    assert(b.status.critical && !battery_shutdown_due(b.status,now));
    battery_sample(&b,now+=30000,3290);
    assert(b.status.sampling && !b.status.critical);
    for (int i=0;i<5;i++) battery_sample(&b,now+=1000,3250);
    battery_sample(&b,now+=1000,0);
    assert(!b.status.critical && !battery_shutdown_due(b.status,now));
    puts("PASS battery estimate, USB-only transients, hysteresis, OTA lockout, shutdown and wrap");
}
int main(void) {
    test_battery_warning();
    test_battery_intervals();
    test_battery_display();
    test_warning_wave();
    test_oversampling();
    test_bursts();
    test_battery();
    test_d395();
    test_light_sequence();
    test_outputs();
    for (unsigned seed = 0; seed < 50; ++seed) {
        World school;
        world_init(&school, seed);
        for (unsigned tick = 0; tick < 1000; ++tick) {
            uint32_t now = tick * 1000 / 60;
            if (tick < 108 && tick % 18 == 0)
                assert(world_reserve(&school, now + 180));
            world_step(&school, now);
        }
        assert(school.accepted == 6 * PORTION && school.landed == school.accepted);
        assert(school.splashes == 6 && school.eaten > 0);
        assert(school.landed == school.eaten + school.sunk);
    }
    World w;
    world_init(&w, 340);
    for (int i = 0; i < SLOTS / 2; i++)
        assert(world_reserve(&w, 10));
    assert(!world_reserve(&w, 10));
    world_step(&w, 9);
    assert(w.landed == 0);
    world_step(&w, 10);
    assert(w.landed == SLOTS && w.splashes == SLOTS / 2);
    puts("PASS single-tank feeding, splash timing, capacity and 50 schools");
}
