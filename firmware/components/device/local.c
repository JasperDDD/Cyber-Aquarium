// Local management for one tank. Outbound OTA uses fixed origins, never a URL from the browser.
#include "device.h"
#include "local.h"
#include "online.h"
#include "tank_assets.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "lwip/sockets.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define PORT 8080
static esp_netif_t *ap_if, *sta_if;
static char ssid[24];
#define TANK_AP_PASSWORD "88888888"
// Retain the 38-byte NVS layout for rollback. Only the admin code is read by this build.
static struct { char legacy_ap[17], admin[21]; } access_code;
static wifi_config_t ap_wifi_cfg;
static nvs_handle_t store;
static atomic_bool configured, online, scanning, ap_active = true, ap_wake_req, sta_forget_req;
static atomic_uint retry_at, reason, ap_touch_at, offline_at, sta_forget_at;
// HTTP handlers run sequentially on the server task. Keep the phone session
// alive while the development machine uploads or checks the new image.
typedef struct {
    char token[33];
    int64_t expires_us;
} Session;
static Session sessions[4];
static httpd_handle_t server;
static esp_err_t (*output_command)(OutputCommand, unsigned);
static OutputStatus (*output_status)(void);
static void (*asset_prepare_cb)(uint8_t role);
static bool (*asset_reload_cb)(uint8_t role);
static bool (*asset_validate_cb)(uint8_t, const uint8_t *, size_t);
static const char *TAG = "local";
extern const char page_gz[] asm("_binary_aq_html_gz_start");
extern const char page_gz_end[] asm("_binary_aq_html_gz_end");

void local_outputs(esp_err_t (*command)(OutputCommand, unsigned), OutputStatus (*status_fn)(void)) {
    output_command = command;
    output_status = status_fn;
}

void local_asset_hooks(void (*prepare)(uint8_t role), bool (*reload)(uint8_t role),
                       bool (*validate)(uint8_t, const uint8_t *, size_t)) {
    asset_prepare_cb = prepare;
    asset_reload_cb = reload;
    asset_validate_cb = validate;
}

bool local_asset_validate(uint8_t role, const uint8_t *data, size_t size) {
    return asset_validate_cb && asset_validate_cb(role, data, size);
}

void local_asset_prepare(uint8_t role) {
    if (asset_prepare_cb) asset_prepare_cb(role);
}

bool local_asset_reload(uint8_t role) {
    return asset_reload_cb ? asset_reload_cb(role) : false;
}

static void random_text(char *out, unsigned size) {
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    uint8_t bytes[32];
    assert(size <= sizeof(bytes));
    esp_fill_random(bytes, size);
    for (unsigned i = 0; i < size; ++i) out[i] = alphabet[bytes[i] & 31];
    out[size] = 0;
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t event, void *data) {
    if (base == IP_EVENT) {
        online = true;
        reason = 0;
        offline_at = 0;
        const ip_event_got_ip_t *ip = data;
        ESP_LOGI(TAG, "LAN http://" IPSTR ":%d/", IP2STR(&ip->ip_info.ip), PORT);
    } else {
        if (online || !offline_at) offline_at = millis();
        online = false;
        reason = ((wifi_event_sta_disconnected_t *)data)->reason;
        retry_at = millis() + 15000;
    }
}

void local_wake_ap(void) {
    ap_touch_at = millis();
    ap_wake_req = true;
}

bool local_ap_active(void) {
    return ap_active;
}

static bool set_station(const wifi_sta_config_t *station) {
    wifi_config_t cfg = {.sta = *station};
    if (esp_wifi_set_config(WIFI_IF_STA, &cfg) != ESP_OK) return false;
    reason = 0;
    retry_at = millis() + 25000;
    configured = true;
    return esp_wifi_connect() == ESP_OK;
}

void local_radio(esp_netif_t *sta, const uint8_t *mac) {
    sta_if = sta;
    ESP_ERROR_CHECK(nvs_open("tank_local", NVS_READWRITE, &store));
    size_t n = sizeof(access_code);
    esp_err_t err = nvs_get_blob(store, "access", &access_code, &n);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        // Only the first provisioning needs a separate radio start for RNG entropy.
        ESP_ERROR_CHECK(esp_wifi_start());
        random_text(access_code.legacy_ap, 16);  // Older firmware requires a 16-character field.
        random_text(access_code.admin, 20);
        ESP_ERROR_CHECK(esp_wifi_stop());
        ESP_ERROR_CHECK(nvs_set_blob(store, "access", &access_code, sizeof(access_code)));
        ESP_ERROR_CHECK(nvs_commit(store));
    } else {
        ESP_ERROR_CHECK(err);
        ESP_ERROR_CHECK(n == sizeof(access_code) &&
                        strnlen(access_code.admin, 21) == 20 ? ESP_OK : ESP_FAIL);
    }
    // Configure security before the AP starts. Never expose an open setup AP.
    ap_if = esp_netif_create_default_wifi_ap();
    assert(ap_if);
    snprintf(ssid, sizeof(ssid), "Aquarium-%02X%02X%02X", mac[3], mac[4], mac[5]);
    wifi_config_t cfg = {.ap = {.password = TANK_AP_PASSWORD, .channel = 6, .beacon_interval = 200,
                                .max_connection = 2, .authmode = WIFI_AUTH_WPA2_PSK}};
    strcpy((char *)cfg.ap.ssid, ssid);
    ap_wifi_cfg = cfg;
    ap_active = true;
    ap_touch_at = millis();
    offline_at = millis();
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(28)); // units of 0.25 dBm
    ESP_LOGI(TAG, "AP %s http://192.168.4.1:%d/", ssid, PORT);
    wifi_sta_config_t station = {0};
    n = sizeof(station);
    if (nvs_get_blob(store, "station", &station, &n) == ESP_OK && n == sizeof(station) &&
        station.ssid[0]) set_station(&station);
}

bool local_connected(void) {
    return online;
}

void local_poll(void) {
    const uint32_t now = millis();
    if (sta_forget_req && !device_maintenance() && delta(now, sta_forget_at) >= 0) {
        sta_forget_req = false;
        configured = false;
        online = false;
        reason = 0;
        offline_at = now;
        esp_wifi_disconnect();
        wifi_config_t empty = {0};
        esp_wifi_set_config(WIFI_IF_STA, &empty);
        ESP_LOGI(TAG, "Cleared saved Wi-Fi station; AP %s ready for provisioning", ssid);
    }
    if (configured && !online && !scanning && !device_maintenance() &&
        delta(now, retry_at) >= 0) {
        retry_at = now + 25000;
        esp_wifi_connect();
    }
    static uint32_t last_ap_check;
    if (device_maintenance() || device_stopping() || scanning ||
        (!ap_wake_req && now - last_ap_check < 1000)) return;
    last_ap_check = now;

    const bool auto_sleep = device_settings().ap_auto != 0;
    const bool manual_wake = atomic_exchange(&ap_wake_req, false);
    if (manual_wake) ap_touch_at = now;

    if (ap_active) {
        wifi_sta_list_t stas = {0};
        if (esp_wifi_ap_get_sta_list(&stas) == ESP_OK && stas.num > 0) {
            ap_touch_at = now;
            return;
        }
        if (!online) {
            ap_touch_at = now;
            return;
        }
        if (auto_sleep && now - ap_touch_at >= AP_IDLE_SLEEP_MS) {
            if (esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK) {
                ap_active = false;
                ESP_LOGI(TAG, "AP %s auto-asleep (LAN online, idle 3 min)", ssid);
            }
        }
    } else {
        const bool lost_lan = !configured || (!online && now - offline_at >= 10000);
        if (manual_wake || !auto_sleep || lost_lan) {
            if (esp_wifi_set_mode(WIFI_MODE_APSTA) == ESP_OK) {
                esp_wifi_set_config(WIFI_IF_AP, &ap_wifi_cfg);
                ap_active = true;
                ap_touch_at = now;
                ESP_LOGI(TAG, "AP %s woke up (manual=%d auto=%d lost_lan=%d)",
                         ssid, (int)manual_wake, (int)auto_sleep, (int)lost_lan);
            }
        }
    }
}

// Explicit request over the physically connected console only. Never log in status.
void local_print_access(void) {
    printf("LOCALINFO %s %s %s\n", ssid, TANK_AP_PASSWORD, access_code.admin);
    fflush(stdout);
}

static esp_netif_ip_info_t station_ip(void) {
    esp_netif_ip_info_t ip = {0};
    if (online) esp_netif_get_ip_info(sta_if, &ip);
    return ip;
}

void local_display_address(char *out, size_t capacity) {
    const esp_netif_ip_info_t ip = station_ip();
    if (ip.ip.addr)
        snprintf(out, capacity, "LAN " IPSTR ":%d", IP2STR(&ip.ip), PORT);
    else
        snprintf(out, capacity, "AP 192.168.4.1:%d", PORT);
}

void local_log_status(void) {
    esp_netif_ip_info_t ip = station_ip();
    const esp_partition_t *p = esp_ota_get_running_partition();
    ESP_LOGI(TAG, "version=%s slot=%s LAN=" IPSTR " port=%d reason=%u",
             esp_app_get_description()->version, p ? p->label : "?", IP2STR(&ip.ip), PORT,
             (unsigned)reason);
}

// Accept only directly attached IPv4 subnets. Do not trust proxy headers.
static esp_netif_t *incoming(httpd_req_t *r) {
    int fd = httpd_req_to_sockfd(r);
    struct sockaddr_storage peer = {0}, local = {0};
    socklen_t n = sizeof(peer);
    if (getpeername(fd, (struct sockaddr *)&peer, &n)) return NULL;
    n = sizeof(local);
    if (getsockname(fd, (struct sockaddr *)&local, &n)) return NULL;
    uint32_t src, dst;
    if (peer.ss_family == AF_INET && local.ss_family == AF_INET) {
        src = ((struct sockaddr_in *)&peer)->sin_addr.s_addr;
        dst = ((struct sockaddr_in *)&local)->sin_addr.s_addr;
    } else if (peer.ss_family == AF_INET6 && local.ss_family == AF_INET6) {
        const struct in6_addr *a = &((struct sockaddr_in6 *)&peer)->sin6_addr;
        const struct in6_addr *b = &((struct sockaddr_in6 *)&local)->sin6_addr;
        if (!IN6_IS_ADDR_V4MAPPED(a) || !IN6_IS_ADDR_V4MAPPED(b)) return NULL;
        memcpy(&src, &a->s6_addr[12], 4);
        memcpy(&dst, &b->s6_addr[12], 4);
    } else return NULL;
    esp_netif_t *ifs[] = {ap_if, sta_if};
    for (int i = 0; i < 2; ++i) {
        esp_netif_ip_info_t ip;
        if (esp_netif_get_ip_info(ifs[i], &ip) == ESP_OK && ip.ip.addr == dst &&
            ip.netmask.addr && !((src ^ dst) & ip.netmask.addr)) return ifs[i];
    }
    return NULL;
}

static esp_err_t reply(httpd_req_t *r, const char *status, const char *body) {
    httpd_resp_set_status(r, status);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
    if (status[0] != '2') {
        httpd_resp_set_hdr(r, "Connection", "close");
        httpd_resp_sendstr(r, body);
        return ESP_FAIL;  // discard any unread request body
    }
    return httpd_resp_sendstr(r, body);
}
static esp_err_t result(httpd_req_t *r, cJSON *obj) {
    char *json = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (!json) return reply(r, "503 Unavailable", "{\"error\":\"busy\"}");
    esp_err_t rc = reply(r, "200 OK", json);
    cJSON_free(json);
    return rc;
}
static bool read_body(httpd_req_t *r, char *buf, size_t capacity) {
    if (!r->content_len || r->content_len >= capacity) return false;
    size_t done = 0;
    while (done < r->content_len) {
        int n = httpd_req_recv(r, buf + done, r->content_len - done);
        if (n <= 0) return false;
        done += n;
    }
    buf[done] = 0;
    return !memchr(buf, 0, done);
}

static esp_err_t login(httpd_req_t *r) {
    static unsigned attempts;
    static uint32_t retry;
    char pwd[24] = {0};
    if (attempts >= 5) {
        if (delta(millis(), retry) < 0)
            return reply(r, "429 Too Many Requests", "{\"error\":\"wait\"}");
        attempts = 0;
    }
    bool ok = read_body(r, pwd, sizeof(pwd)) && r->content_len == 20 &&
              !mbedtls_ct_memcmp(access_code.admin, pwd, 20);
    mbedtls_platform_zeroize(pwd, sizeof(pwd));
    if (!ok) {
        ++attempts;
        retry = millis() + 30000;
        return reply(r, "401 Unauthorized", "{\"error\":\"login\"}");
    }
    attempts = 0;
    Session *s = sessions;
    for (int i = 1; i < 4; ++i)
        if (sessions[i].expires_us < s->expires_us) s = &sessions[i];
    random_text(s->token, 32);
    s->expires_us = esp_timer_get_time() + 1800000000LL;
    char data[64];
    snprintf(data, sizeof(data), "{\"token\":\"%s\"}", s->token);
    return reply(r, "200 OK", data);
}

bool checkpoint_read(OtaCheckpoint *cp) {
    size_t n = sizeof(*cp);
    return nvs_get_blob(store, "ota_pool_v2", cp, &n) == ESP_OK && n == sizeof(*cp) &&
           (cp->role == ASSET_ROLE_APP || cp->role == ASSET_ROLE_REEF || cp->role == ASSET_ROLE_BGM) &&
           cp->offset > 0 && cp->offset < cp->length && cp->offset % OTA_CHECKPOINT_SIZE == 0 &&
           cp->version[31] == 0;
}

bool checkpoint_save(const OtaCheckpoint *cp) {
    esp_err_t err = cp ? nvs_set_blob(store, "ota_pool_v2", cp, sizeof(*cp)) :
                        nvs_erase_key(store, "ota_pool_v2");
    if (!cp && err == ESP_ERR_NVS_NOT_FOUND) return true;
    return err == ESP_OK && nvs_commit(store) == ESP_OK;
}

static void add_build(cJSON *obj, const char *name, const esp_app_desc_t *app) {
    char id[17];
    for (unsigned i = 0; i < 8; ++i)
        snprintf(id + i * 2, 3, "%02x", app->app_elf_sha256[i]);
    cJSON_AddStringToObject(obj, name, id);
}

static esp_err_t info(httpd_req_t *r, bool ap) {
    cJSON *obj = cJSON_CreateObject();
    const esp_partition_t *run = esp_ota_get_running_partition(), *boot = esp_ota_get_boot_partition();
    esp_netif_ip_info_t ip = station_ip();
    char address[20];
    snprintf(address, sizeof(address), IPSTR, IP2STR(&ip.ip));
    wifi_ap_record_t router;
    cJSON_AddStringToObject(obj, "ap", ssid);
    cJSON_AddStringToObject(obj, "version", esp_app_get_description()->version);
    cJSON_AddStringToObject(obj, "slot", run ? run->label : "?");
    esp_ota_img_states_t state;
    const bool confirmed = run && esp_ota_get_state_partition(run, &state) == ESP_OK &&
                           state == ESP_OTA_IMG_VALID;
    cJSON_AddBoolToObject(obj, "confirmed", confirmed);
    cJSON_AddStringToObject(obj, "role", "tank");
    add_build(obj, "build", esp_app_get_description());
    int8_t tx = 0;
    if (esp_wifi_get_max_tx_power(&tx) == ESP_OK)
        cJSON_AddNumberToObject(obj, "tx_limit_dbm", tx / 4.0);
    cJSON_AddNumberToObject(obj, "reset_reason", esp_reset_reason());
    cJSON_AddNumberToObject(obj, "free_heap", esp_get_free_heap_size());
    cJSON_AddStringToObject(obj, "ip", address);
    cJSON_AddBoolToObject(obj, "via_ap", ap);
    cJSON_AddBoolToObject(obj, "ap_active", ap_active);
    cJSON_AddBoolToObject(obj, "ap_auto", device_settings().ap_auto != 0);
    cJSON_AddBoolToObject(obj, "ready", device_is_ready());
    online_status(obj, online);
    cJSON_AddBoolToObject(obj, "configured", configured);
    cJSON_AddNumberToObject(obj, "reason", reason);
    cJSON_AddNumberToObject(obj, "uptime", millis()/1000);
    cJSON_AddNumberToObject(obj, "resume_block", OTA_CHECKPOINT_SIZE);
    BatteryStatus b = device_battery();
    cJSON *battery = cJSON_AddObjectToObject(obj, "battery");
    cJSON_AddStringToObject(battery, "state", b.sampling ? "sampling" : !b.mv ? "unknown" :
                            b.critical ? "critical" : b.low ? "low" : "normal");
    if (b.mv) {
        cJSON_AddNumberToObject(battery, "mv", b.mv);
        cJSON_AddNumberToObject(battery, "estimate_mv", b.estimate_mv);
        cJSON_AddNumberToObject(battery, "percent", battery_percent(b.estimate_mv));
    } else {
        cJSON_AddNullToObject(battery, "mv");
        cJSON_AddNullToObject(battery, "estimate_mv");
        cJSON_AddNullToObject(battery, "percent");
    }
    cJSON_AddBoolToObject(battery, "low", b.low);
    cJSON_AddBoolToObject(battery, "ota_blocked", battery_ota_blocked(b));
    cJSON_AddNumberToObject(battery, "warning_interval_s", b.warn_interval_s);
    cJSON_AddNumberToObject(battery, "warning_wait_s", b.warn_wait_s);
    cJSON_AddNumberToObject(battery, "warning_cooldown_s", b.warn_cooldown_s);
    cJSON_AddBoolToObject(battery, "warning_due", b.warn_due);
    cJSON_AddStringToObject(battery, "reason", b.reason ? b.reason : "sampling");
    cJSON *diag = cJSON_AddObjectToObject(battery, "adc");
    cJSON_AddNumberToObject(diag, "groups", b.groups);
    cJSON_AddNumberToObject(diag, "wide", b.wide);
    cJSON_AddNumberToObject(diag, "rejected", b.rejected);
    cJSON_AddNumberToObject(diag, "valid", b.valid);
    if (b.valid) {
        cJSON_AddNumberToObject(diag, "window_min_mv", b.window_min);
        cJSON_AddNumberToObject(diag, "window_max_mv", b.window_max);
    }
    if (b.burst.code) {
        cJSON_AddStringToObject(diag, "error", esp_err_to_name(b.burst.code));
    } else if (b.groups && millis() - b.sampled_at <= BAT_MAX_GAP_MS) {
        cJSON_AddNumberToObject(diag, "raw_min", b.burst.raw_min);
        cJSON_AddNumberToObject(diag, "raw_max", b.burst.raw_max);
        cJSON_AddNumberToObject(diag, "unfiltered_min_mv", b.burst.unfiltered_min);
        cJSON_AddNumberToObject(diag, "unfiltered_max_mv", b.burst.unfiltered_max);
        cJSON_AddNumberToObject(diag, "samples_per_mean", BAT_OVERSAMPLE);
        cJSON_AddNumberToObject(diag, "pin_min_mv", b.burst.pin_min);
        cJSON_AddNumberToObject(diag, "pin_max_mv", b.burst.pin_max);
        cJSON_AddNumberToObject(diag, "pin_mv", b.burst.pin_mv);
        cJSON_AddNumberToObject(diag, "cluster_mv", b.burst.cluster_mv);
        cJSON_AddNumberToObject(diag, "sample_mv", b.burst.cell_mv);
    }
    if (output_status) {
        OutputStatus s = output_status();
        cJSON *media = cJSON_AddObjectToObject(obj, "outputs");
        cJSON_AddNumberToObject(media, "frames", s.frames);
        cJSON_AddNumberToObject(media, "target_fps", s.fps);
        cJSON_AddNumberToObject(media, "animation_frames", s.animation_frames);
        cJSON_AddNumberToObject(media, "animation_tick", s.animation_tick);
        cJSON_AddNumberToObject(media, "animation_skips", s.animation_skips);
        cJSON_AddNumberToObject(media, "vsyncs", s.syncs);
        cJSON_AddBoolToObject(media, "scanning", s.scanning);
        cJSON_AddBoolToObject(media, "backlight", s.light_on);
        cJSON_AddNumberToObject(media, "duty_1024", s.duty);
        cJSON_AddNumberToObject(media, "target_1024", s.target);
        cJSON_AddNumberToObject(media, "theme", s.theme);
        cJSON_AddNumberToObject(media, "lens_mm", s.lens_mm);
        cJSON_AddBoolToObject(media, "bold", s.bold);
        cJSON_AddBoolToObject(media, "fixed", s.fixed);
        cJSON_AddBoolToObject(media, "thoughts", s.thoughts);
        cJSON_AddNumberToObject(media, "max_fill_us", s.max_fill_us);
        cJSON_AddNumberToObject(media, "slow_blocks", s.slow_blocks);
        cJSON_AddBoolToObject(media, "drawing", s.drawing);
        cJSON_AddBoolToObject(media, "reading_pixels", s.reading);
        cJSON_AddBoolToObject(media, "still", s.still);
        cJSON_AddNumberToObject(media, "scan_starts", s.starts);
        cJSON_AddNumberToObject(media, "scan_gaps", s.gaps);
        cJSON_AddNumberToObject(media, "remaining_ms", s.light_ms);
        cJSON_AddBoolToObject(media, "continuous", true);
        cJSON_AddBoolToObject(media, "panel_error", s.panel_error);
        cJSON_AddBoolToObject(media, "audio_active", s.audio_active);
        cJSON_AddBoolToObject(media, "audio_error", s.audio_error);
        cJSON_AddNumberToObject(media, "tones_sent", s.tones);
        cJSON_AddNumberToObject(media, "warnings_sent", s.warnings);
        cJSON_AddNumberToObject(media, "volume", s.volume);
        cJSON_AddBoolToObject(media, "bgm_wanted", s.bgm_wanted);
        cJSON_AddBoolToObject(media, "bgm_playing", s.bgm_playing);
        cJSON_AddNumberToObject(media, "bgm_track", s.bgm_track);
        cJSON_AddNumberToObject(media, "bgm_tracks", s.bgm_tracks);
        cJSON_AddBoolToObject(media, "reef_ready", s.reef_ready);
    }
    const esp_partition_t *pool = tank_asset_partition();
    cJSON_AddStringToObject(obj, "layout", pool ? "pool-16mb-v2" : "unknown");
    cJSON *assets = cJSON_AddObjectToObject(obj, "assets");
    uint32_t free_bytes = pool ? ASSET_CAPACITY : 0;
    const struct { const char *name; uint8_t role; } kinds[2] = {
        {"reef", ASSET_ROLE_REEF}, {"bgm", ASSET_ROLE_BGM}
    };
    for (int i = 0; i < 2; ++i) {
        TankAssetInfo ai = tank_asset_status(kinds[i].role);
        cJSON *entry = cJSON_AddObjectToObject(assets, kinds[i].name);
        cJSON_AddBoolToObject(entry, "present", ai.present);
        cJSON_AddBoolToObject(entry, "valid", ai.valid);
        cJSON_AddNumberToObject(entry, "bytes", ai.bytes);
        free_bytes -= ai.allocated;
        cJSON_AddNumberToObject(entry, "capacity", ai.capacity);
        cJSON_AddNumberToObject(entry, "allocated", ai.allocated);
        cJSON_AddNumberToObject(entry, "staged_max", ai.staged_max);
        if (ai.valid) {
            cJSON_AddStringToObject(entry, "version", ai.version);
            cJSON_AddStringToObject(entry, "sha", ai.sha_short);
        }
    }
    cJSON_AddNumberToObject(assets, "total", pool ? ASSET_CAPACITY : 0);
    cJSON_AddNumberToObject(assets, "free", free_bytes);
    OtaCheckpoint cp;
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    const char *resume_kind = NULL;
    if (checkpoint_read(&cp)) {
        AssetPlan plan;
        if (cp.role == ASSET_ROLE_APP && run && boot && next && run->address == boot->address &&
            cp.slot == next->address && cp.length <= next->size) {
            resume_kind = "app";
        } else if (pool && (cp.role == ASSET_ROLE_REEF || cp.role == ASSET_ROLE_BGM) &&
                   !tank_asset_committed(cp.role, cp.length, cp.version, cp.digest) &&
                   tank_asset_plan(cp.role, cp.length, &plan) && cp.slot == pool->address + plan.write &&
                   (plan.write != plan.data || !tank_asset_status(cp.role).allocated)) {
            resume_kind = cp.role == ASSET_ROLE_REEF ? "reef" : "bgm";
        }
    }
    if (resume_kind) {
        char hex[65];
        for (unsigned i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", cp.digest[i]);
        cJSON *saved = cJSON_AddObjectToObject(obj, "resume");
        cJSON_AddStringToObject(saved, "kind", resume_kind);
        cJSON_AddStringToObject(saved, "sha256", hex);
        cJSON_AddStringToObject(saved, "version", cp.version);
        cJSON_AddNumberToObject(saved, "offset", cp.offset);
        cJSON_AddNumberToObject(saved, "size", cp.length);
    }
    if (online && esp_wifi_sta_get_ap_info(&router) == ESP_OK) {
        cJSON_AddStringToObject(obj, "ssid", (char *)router.ssid);
        cJSON_AddNumberToObject(obj, "channel", router.primary);
        cJSON_AddNumberToObject(obj, "rssi", router.rssi);
    }
    if (boot && run && boot->address != run->address) {
        esp_app_desc_t desc;
        if (esp_ota_get_partition_description(boot, &desc) == ESP_OK) {
            cJSON_AddStringToObject(obj, "pending", desc.version);
            add_build(obj, "pending_build", &desc);
        }
    }
    return result(r, obj);
}

static esp_err_t scan(httpd_req_t *r) {
    wifi_scan_config_t opt = {.scan_time.active = {.min = 40, .max = 90}};
    static wifi_ap_record_t records[18];
    uint16_t count = 18;
    scanning = true;
    esp_err_t err = esp_wifi_scan_start(&opt, true);
    if (err == ESP_OK) err = esp_wifi_scan_get_ap_records(&count, records);
    scanning = false;
    if (err != ESP_OK) return reply(r, "409 Conflict", "{\"error\":\"scan\"}");
    cJSON *list = cJSON_CreateArray();
    for (unsigned i = 0; i < count; ++i) {
        if (!records[i].ssid[0] || records[i].authmode == WIFI_AUTH_OPEN) continue;
        cJSON_AddItemToArray(list, cJSON_CreateString((char *)records[i].ssid));
    }
    return result(r, list);
}

static esp_err_t join(httpd_req_t *r) {
    char buf[512];
    if (!read_body(r, buf, sizeof(buf))) return reply(r, "400 Bad Request", "{\"error\":\"wifi\"}");
    cJSON *obj = cJSON_Parse(buf);
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "ssid"));
    const char *pwd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, "password"));
    bool ok = name && pwd && strlen(name) >= 1 && strlen(name) <= 32 &&
              strlen(pwd) >= 8 && strlen(pwd) <= 63;
    wifi_sta_config_t sta = {0};
    if (ok) {
        memcpy(sta.ssid, name, strlen(name));
        memcpy(sta.password, pwd, strlen(pwd));
        sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        sta.pmf_cfg.capable = true;
    }
    if (pwd) mbedtls_platform_zeroize((void *)pwd, strlen(pwd));
    cJSON_Delete(obj);
    mbedtls_platform_zeroize(buf, sizeof(buf));
    if (!ok) return reply(r, "400 Bad Request", "{\"error\":\"wifi\"}");
    sta_forget_req = false;
    configured = false;
    online = false;
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(150));
    ok = set_station(&sta);
    if (ok) ok = nvs_set_blob(store, "station", &sta, sizeof(sta)) == ESP_OK && nvs_commit(store) == ESP_OK;
    mbedtls_platform_zeroize(&sta, sizeof(sta));
    return ok ? reply(r, "202 Accepted", "{\"connecting\":true}") :
                reply(r, "503 Unavailable", "{\"error\":\"connect\"}");
}

static esp_err_t forget(httpd_req_t *r) {
    if (!device_is_ready() || device_maintenance() || device_stopping() || scanning)
        return reply(r, "409 Conflict", "{\"error\":\"busy\"}");
    esp_err_t err = nvs_erase_key(store, "station");
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
        return reply(r, "503 Unavailable", "{\"error\":\"wifi\"}");
    if (err == ESP_OK && nvs_commit(store) != ESP_OK)
        return reply(r, "503 Unavailable", "{\"error\":\"wifi\"}");
    const uint32_t now = millis();
    configured = false;
    reason = 0;
    offline_at = now;
    ap_touch_at = now;
    ap_wake_req = false;
    if (!ap_active) {
        if (esp_wifi_set_mode(WIFI_MODE_APSTA) == ESP_OK) {
            esp_wifi_set_config(WIFI_IF_AP, &ap_wifi_cfg);
            ap_active = true;
            ESP_LOGI(TAG, "AP %s woke up for Wi-Fi reset", ssid);
        } else {
            ap_wake_req = true;
        }
    }
    sta_forget_at = now + 350;
    sta_forget_req = true;
    char out[96];
    snprintf(out, sizeof(out), "{\"cleared\":true,\"ap\":\"%s\"}", ssid);
    return reply(r, "200 OK", out);
}

// Exact decimal body, no trailing bytes, sign, whitespace or overflow.
static bool parse_volume(const char *value, unsigned *out) {
    unsigned n = 0;
    if (!*value) return false;
    for (unsigned i = 0; value[i]; ++i) {
        if (i >= 3 || value[i] < '0' || value[i] > '9') return false;
        n = 10*n + (unsigned)(value[i]-'0');
    }
    if (n > 100) return false;
    *out = n;
    return true;
}

static bool parse_light_duty(const char *value, unsigned *out) {
    unsigned n = 0;
    if (!*value) return false;
    for (unsigned i = 0; value[i]; ++i) {
        if (i >= 4 || value[i] < '0' || value[i] > '9') return false;
        n = 10*n + (unsigned)(value[i]-'0');
    }
    if (n < 32 || n > 1024) return false;
    *out = n;
    return true;
}

// Shared by local uploads and the outbound HTTPS worker. A successful
// caller owns maintenance until local_web_end(), even on transport errors.
const char *local_ota_begin(void) {
    if (battery_ota_blocked(device_battery())) return "battery";
    if (!local_web_begin()) return "busy";
    if (output_status) {
        OutputStatus s = output_status();
        if (s.light_on || s.audio_active || s.drawing || s.reading) {
            local_web_end();
            return "output_busy";
        }
    }
    return NULL;
}

static esp_err_t request(httpd_req_t *r) {
    esp_netif_t *net = incoming(r);
    if (!net) return reply(r, "403 Forbidden", "{\"error\":\"subnet\"}");
    if (net == ap_if) ap_touch_at = millis();
    if (!strcmp(r->uri, "/")) {
        httpd_resp_set_type(r, "text/html; charset=utf-8");
        httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
        httpd_resp_set_hdr(r, "Vary", "Accept-Encoding");
        httpd_resp_set_hdr(r, "Cache-Control", "no-store");
        httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
        httpd_resp_set_hdr(r, "Content-Security-Policy",
            "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; img-src data:; frame-ancestors 'none'");
        return httpd_resp_send(r, page_gz, (ssize_t)(page_gz_end - page_gz));
    }
    if (!strcmp(r->uri, "/api/login")) return login(r);
    // This is intentionally an open same-subnet control page. incoming()
    // remains the access boundary. OTA still requires X-Power and a valid
    // AQU1 signature in local_install().
    if (!strcmp(r->uri, "/api/status")) return info(r, net == ap_if);
    if (!strcmp(r->uri, "/api/control")) {
        char action[24];
        if (!read_body(r, action, sizeof(action)))
            return reply(r, "400 Bad Request", "{\"error\":\"command\"}");
        OutputCommand cmd;
        unsigned value = 0;
        if (!strcmp(action, "screen_on")) cmd = PANEL_ON;
        else if (!strcmp(action, "screen_off")) cmd = PANEL_OFF;
        else if (!strncmp(action, "volume:", 7) && parse_volume(action+7, &value))
            cmd = SPEAKER_VOLUME;
        else if (!strcmp(action, "toggle_mute")) cmd = TOGGLE_MUTE;
        else if (!strcmp(action, "tone")) cmd = SPEAKER_TONE;
        else if (!strcmp(action, "tone_soft")) cmd = SPEAKER_SOFT;
        else if (!strcmp(action, "tone_high")) cmd = SPEAKER_HIGH;
        else if (!strcmp(action, "tone_boost")) cmd = SPEAKER_BOOST;
        else if (!strcmp(action, "tone_battery")) cmd = SPEAKER_BATTERY_PREVIEW;
        else if (!strncmp(action, "light:", 6) && parse_light_duty(action+6, &value))
            cmd = LIGHT_DUTY;
        else if (!strcmp(action, "light_night")) cmd = LIGHT_NIGHT_CMD;
        else if (!strcmp(action, "light_low")) cmd = LIGHT_LOW;
        else if (!strcmp(action, "light_normal")) cmd = LIGHT_NORMAL;
        else if (!strcmp(action, "light_prism")) cmd = LIGHT_PRISM;
        else if (!strcmp(action, "theme_0")) cmd = THEME_CLASSIC;
        else if (!strcmp(action, "theme_1")) cmd = THEME_NIGHT;
        else if (!strcmp(action, "theme_2")) cmd = THEME_WARM;
        else if (!strcmp(action, "theme_3")) cmd = THEME_VIVID;
        else if (!strcmp(action, "line_normal")) cmd = LINE_NORMAL;
        else if (!strcmp(action, "line_bold")) cmd = LINE_BOLD;
        else if (!strcmp(action, "window_50")) cmd = WINDOW_50;
        else if (!strcmp(action, "window_60")) cmd = WINDOW_60;
        else if (!strcmp(action, "window_70")) cmd = WINDOW_70;
        else if (!strcmp(action, "window_80") || !strcmp(action, "window_full")) cmd = WINDOW_FULL;
        else if (!strcmp(action, "thoughts_on")) cmd = THOUGHTS_ON;
        else if (!strcmp(action, "thoughts_off")) cmd = THOUGHTS_OFF;
        else if (!strcmp(action, "view_auto")) cmd = VIEW_AUTO;
        else if (!strcmp(action, "view_fixed")) cmd = VIEW_FIXED;
        else if (!strcmp(action, "display_defaults")) cmd = DISPLAY_DEFAULTS;
        else if (!strcmp(action, "feed_test")) cmd = FEED_TEST;
        else if (!strcmp(action, "tap_glass")) cmd = TAP_GLASS;
        else if (!strcmp(action, "preview_boot")) cmd = PREVIEW_BOOT;
        else if (!strcmp(action, "preview_shutdown")) cmd = PREVIEW_SHUTDOWN;
        else if (!strcmp(action, "bgm_toggle")) cmd = BGM_TOGGLE;
        else if (!strcmp(action, "bgm_on")) cmd = BGM_ON;
        else if (!strcmp(action, "bgm_off")) cmd = BGM_OFF;
        else if (!strcmp(action, "bgm_next")) cmd = BGM_NEXT;
        else if (!strcmp(action, "ap_auto_on")) cmd = AP_AUTO_ON;
        else if (!strcmp(action, "ap_auto_off")) cmd = AP_AUTO_OFF;
        else if (!strcmp(action, "ap_wake")) cmd = AP_WAKE;
        else return reply(r, "400 Bad Request", "{\"error\":\"command\"}");
        if (!output_command || !device_is_ready() || device_maintenance() || device_stopping() ||
            (cmd == SPEAKER_BATTERY_PREVIEW && device_battery().critical))
            return reply(r, "409 Conflict", "{\"error\":\"busy\"}");
        esp_err_t err = output_command(cmd, value);
        if (err == ESP_ERR_INVALID_STATE)
            return reply(r, "409 Conflict", "{\"error\":\"output_busy\"}");
        if ((cmd == SPEAKER_TONE || cmd == SPEAKER_SOFT || cmd == SPEAKER_HIGH ||
             cmd == SPEAKER_BOOST || cmd == SPEAKER_BATTERY_PREVIEW) && err != ESP_OK)
            return reply(r, "503 Unavailable", "{\"error\":\"tone_failed\"}");
        if (err != ESP_OK)
            return reply(r, "503 Unavailable", "{\"error\":\"output_failed\"}");
        return info(r, net == ap_if);
    }
    if (!strcmp(r->uri, "/api/logout")) {
        return reply(r, "200 OK", "{}");
    }
    if (!strcmp(r->uri, "/api/forget")) return forget(r);
    bool remote = !strcmp(r->uri, "/api/online");
    if (remote || !strcmp(r->uri, "/api/ota")) {
        char action[16], ack[12], file[17] = {0};
        if (remote && !read_body(r, action, sizeof(action)))
            return reply(r, "400 Bad Request", "{\"error\":\"command\"}");
        if (!remote || !strcmp(action, "install")) {
            if (httpd_req_get_hdr_value_str(r, "X-Power", ack, sizeof(ack)) != ESP_OK || strcmp(ack, "stable"))
                return reply(r, "400 Bad Request", "{\"error\":\"power\"}");
            if (remote && httpd_req_get_hdr_value_str(r, "X-OTA-Offer", file, sizeof(file)) != ESP_OK)
                return reply(r, "400 Bad Request", "{\"error\":\"changed\"}");
        }
        const char *failure = remote ? online_request(action, file) : local_ota_begin();
        if (failure) {
            char buf[64];
            snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", failure);
            return reply(r, "409 Conflict", buf);
        }
        if (remote) return reply(r, "200 OK", "{\"accepted\":true}");
        uint8_t role = 0;
        bool applied = false;
        const char *err = local_install(r, &role, &applied);
        local_web_end();
        if (err) {
            char buf[64];
            snprintf(buf, sizeof(buf), "{\"error\":\"%s\"}", err);
            ESP_LOGW(TAG, "OTA rejected %s", err);
            return reply(r, "400 Bad Request", buf);
        }
        const char *kind = role == ASSET_ROLE_REEF ? "reef" :
                           role == ASSET_ROLE_BGM  ? "bgm"  : "app";
        char ok_buf[96];
        snprintf(ok_buf, sizeof(ok_buf), "{\"staged\":true,\"applied\":%s,\"kind\":\"%s\"}",
                 applied ? "true" : "false", kind);
        return reply(r, "200 OK", ok_buf);
    }
    if (net != ap_if) return reply(r, "403 Forbidden", "{\"error\":\"ap_only\"}");
    if (device_maintenance()) return reply(r, "409 Conflict", "{\"error\":\"busy\"}");
    if (!strcmp(r->uri, "/api/scan")) return scan(r);
    if (!strcmp(r->uri, "/api/join")) return join(r);
    return reply(r, "404 Not Found", "{}");
}

bool local_start(void) {
    static const char *urls[] = {"/", "/api/status", "/api/login", "/api/logout", "/api/scan",
                                 "/api/join", "/api/forget", "/api/ota", "/api/control", "/api/online"};
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = sizeof(urls)/sizeof(urls[0]);
    cfg.server_port = PORT;
    cfg.max_open_sockets = 2;
    cfg.max_req_hdr_len = 1536;
    cfg.stack_size = 6144;
    cfg.recv_wait_timeout = 30;
    cfg.lru_purge_enable = true;
    online_start(store);
    esp_err_t err = httpd_start(&server, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Local server start failed: %s", esp_err_to_name(err));
        return false;
    }
    for (unsigned i = 0; i < sizeof(urls)/sizeof(urls[0]); ++i) {
        httpd_uri_t route = {.uri = urls[i], .method = i < 2 ? HTTP_GET : HTTP_POST, .handler = request};
        err = httpd_register_uri_handler(server, &route);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Local route %s failed: %s", urls[i], esp_err_to_name(err));
            httpd_stop(server);
            server = NULL;
            return false;
        }
    }
    ESP_LOGI(TAG, "Local server ready port=%d", PORT);
    return true;
}
