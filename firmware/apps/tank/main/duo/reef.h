#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "aqd5_lz4.h"
#include "reef_pet.h"

// 帧时钟只由应用任务更新。队列传入确定的帧号，渲染任务不再读第二个时钟。
enum { REEF_FPS = 24 };
#define REEF_HOLD UINT32_MAX
typedef struct {
    uint64_t deadline;
    uint32_t next;
} ReefClock;

// 以微秒乘帧率保存绝对期限，保留 1/24 秒的分数部分。
// 漏过期限时只发最新帧。熄屏、静止对照和升级期间暂停进度。
static inline bool reef_due(ReefClock *c, uint64_t now_us, bool running,
                            uint32_t period, uint32_t *tick) {
    if (!running || !period) {
        c->deadline = 0;
        return false;
    }
    const uint64_t now = now_us * REEF_FPS;
    if (now < c->deadline) return false;
    if (!c->deadline) c->deadline = now;
    const uint64_t late = (now - c->deadline) / 1000000;
    if (late) c->next = (c->next + late) % period;
    *tick = c->next;
    if (++c->next == period) c->next = 0;
    c->deadline += (late + 1) * 1000000;
    return true;
}

typedef struct {
    unsigned at, track;
    int home_x, guest_x, landing[3];
    uint8_t look, nod, up, cheer, clap;
    bool whole;
} ReefFeed;

typedef struct {
    unsigned hero, guest, back;
    int x, gx, dir;
    uint8_t thought;
} ReefPose;

enum {
    REEF_TRANS_NONE = 0,
    REEF_TRANS_BOOT = 1,
    REEF_TRANS_SHUTDOWN = 2,
    REEF_BOOT_FRAMES = 50,
    REEF_SHUTDOWN_FRAMES = 52,
};

typedef struct {
    const uint8_t *data;
    size_t size;
    uint16_t color[16], base_color[16], x[301], y[309];
    unsigned frames, lens, width, height, action, delay, theme;
    unsigned tracks, loop_tracks, backgrounds, cycle, cursor;
    unsigned feed_track, feed_duo_track;
    ReefFeed feed;
    bool feeding, feed_pending;
    uint32_t tap_at;
    uint8_t tap_x, tap_y;
    bool tapping;
    bool is_aqd5;
    bool is_aqd6;
    bool hide_thoughts;
    bool pet_mode;
    uint8_t trans_mode;
    uint8_t trans_frame;
    bool shutdown_done;
    bool hold_cue;
    bool moon_pre_risen;
    bool bgm_on;
    uint8_t hold_cue_tick;
    Aqd5Index aqd5;
    ReefPet pet;
} ReefPlayer;

bool reef_init(ReefPlayer *p, const uint8_t *data, size_t size);
// 高速 8-bit 调色板索引画布接口（ESP32-S3 主渲染路径 & WASM 零查表路径，480x480 满帧 24 FPS）。
bool reef_draw_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens, uint32_t tick,
                   const char *address);
bool reef_show_idx(ReefPlayer *p, uint8_t *idx480, unsigned lens, unsigned track, unsigned tick);
// 仅静止对照和背光预热传入非空地址指针，此时保持当前画格（RGB565 兼容接口）。
bool reef_draw(ReefPlayer *p, uint16_t *frame, unsigned lens, uint32_t tick,
               const char *address);

// 请求从下一次有效动画帧开始投喂。画面保持期间不消费请求。
void reef_trigger_feed(ReefPlayer *p);
bool reef_plan_feed(ReefPlayer *p, unsigned start, ReefFeed *f);
bool reef_pose(const ReefPlayer *p, unsigned track, unsigned tick, const ReefFeed *f,
               unsigned age, ReefPose *pose);
bool reef_show(ReefPlayer *p, uint16_t *frame, unsigned lens, unsigned track, unsigned tick);
unsigned reef_length(const ReefPlayer *p, unsigned track);
// 统一 RLE 图层字节流访问接口（AQD4/AQD5/AQD6 兼容），供离线工具与单测使用。
bool reef_layer_bytes(const ReefPlayer *p, unsigned id, const uint8_t **ptr, size_t *len);
// 逻辑 300x308 角色轮廓包络计算（同时兼容 AQD4 / AQD5 / AQD6 紧致裁剪+镜像精灵），供 verify_slots 使用。
bool reef_sprite_bounds(const ReefPlayer *p, unsigned sprite_id,
                        int16_t left[308], int16_t right[308], int16_t *minx, int16_t *maxx);
// 零 Flash 氛围色板切换：0=经典青蓝（默认），1=幽夜深蓝，2=暖礁微光。
void reef_set_theme(ReefPlayer *p, unsigned theme);
// 零 Flash 昼夜节律自动色板映射（06..16 经典青蓝，05/17..20 暖礁微光，21..04 幽夜深蓝）。
unsigned reef_theme_for_hour(unsigned hour);
// 零 Flash 敲缸/近场轻触互动：在逻辑开窗 (x, y) 处触发 24 帧同心青色涟漪 + 3 颗惊起微泡。
void reef_trigger_tap(ReefPlayer *p, unsigned x, unsigned y);
// 开关角色思考气泡与轻漫画情绪符号（默认开启）。
void reef_set_thoughts(ReefPlayer *p, bool enabled);
// 1.2.0 活体水宠物理 + 实时自主 AI 模式开关（AQD6 默认开启；关闭则回退离线剧本轨道）。
void reef_set_pet_mode(ReefPlayer *p, bool enabled);
// 为实时自主水宠 AI 注入随机种子（ESP32-S3 开机可用 esp_random()，测试/审阅页可固定复现）。
void reef_pet_seed(ReefPlayer *p, uint32_t seed);
// 1.4.8 对称「巨浪入缸 / 巨浪退场」开关机大片（开机 50 帧 L->R 直接巨浪揭幕；关机 52 帧 R->L）
// 及长按 SW1 满 2 秒右缘蓄势浪峰提示、短按休眠直接熄屏与唤醒续播接口。
void reef_start_boot_anim(ReefPlayer *p);
void reef_start_shutdown_anim(ReefPlayer *p);
void reef_set_hold_cue(ReefPlayer *p, bool active);
void reef_wake_resume(ReefPlayer *p);
void reef_notify_audio_cue(ReefPlayer *p, bool unmuted_or_skip);
void reef_set_bgm_playing(ReefPlayer *p, bool playing);
bool reef_shutdown_done(const ReefPlayer *p);
uint8_t reef_trans_mode(const ReefPlayer *p);
uint8_t reef_trans_frame(const ReefPlayer *p);
