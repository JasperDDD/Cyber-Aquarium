// Outbound-only updater. Neither the LAN caller nor the signed feed supplies URLs.
#include "device.h"
#include "local.h"
#include "online.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_mac.h"
#include "esp_netif_sntp.h"
#include "esp_tls_errors.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include <time.h>

#define FEED_URL "https://jasperddd.github.io/Cyber-Aquarium/ota/latest.json"
#define RELEASE_ROOT "https://github.com/JasperDDD/Cyber-Aquarium/releases/download/"
#define CLOCK_MIN_EPOCH 1704067200LL  // 2024-01-01 UTC
#define CLOCK_WAIT_MS 60000
_Static_assert(CONFIG_LWIP_SNTP_MAX_SERVERS >= 3, "Enable all three OTA time servers");
static const char *TAG = "online";

typedef struct {
    esp_http_client_handle_t http;
    char *location;
    char range[64];
    bool bad_header;
    int code;
    int64_t length;
} Download;

typedef enum { IDLE, CHECK, INSTALL } Job;
static nvs_handle_t settings;
static char device_id[33];
static uint8_t selector[TARGET_BYTES];
static SemaphoreHandle_t lock;
static TaskHandle_t worker;
static atomic_uint received;
// The worker never holds this mutex while waiting for network I/O.
static struct {
    Job job;
    bool automatic;
    const char *phase, *error, *stage;
    unsigned failures;
    int http_status;
    int64_t checked, next;
    OnlineOffer offer;
} state = {.phase = "idle"};

const uint8_t *online_target(void) {
    return device_id[0] ? selector : NULL;
}

static bool load_identity(void) {
    // Salt the factory MAC. Neither the MAC nor the local ID is in the feed or request.
    uint8_t input[22], digest[32], tag[32];
    size_t n = 16;
    esp_err_t err = nvs_get_blob(settings, "ota_salt", input, &n);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        esp_fill_random(input, 16);
        if (nvs_set_blob(settings, "ota_salt", input, 16) != ESP_OK ||
            nvs_commit(settings) != ESP_OK) return false;
    } else if (err != ESP_OK || n != 16) return false;
    if (esp_efuse_mac_get_default(input+16) != ESP_OK ||
        !ota_digest(input, sizeof(input), digest)) return false;
    if (!ota_digest(digest, 16, tag)) return false;
    online_hex(device_id, digest, 16);
    memcpy(selector, tag, TARGET_BYTES);
    return true;
}

static void progress(const char *stage, int http_status) {
    xSemaphoreTake(lock, portMAX_DELAY);
    state.stage = stage;
    state.http_status = http_status;
    xSemaphoreGive(lock);
}

static const char *connection_error(esp_http_client_handle_t http) {
    int code = 0, flags = 0;
    esp_err_t err = esp_http_client_get_and_clear_last_tls_error(http, &code, &flags);
    ESP_LOGW(TAG, "HTTPS open failed: %s, TLS %d, verification flags %d",
             esp_err_to_name(err), code, flags);
    if (flags) return "certificate";
    if (err == ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME) return "dns";
    if (err == ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT ||
        err == ESP_ERR_ESP_TLS_SERVER_HANDSHAKE_TIMEOUT) return "timeout";
    if (code || err == ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED) return "tls";
    return "network";
}

static esp_err_t header_event(esp_http_client_event_t *ev) {
    if (ev->event_id != HTTP_EVENT_ON_HEADER) return ESP_OK;
    Download *d = ev->user_data;
    const char *v = ev->header_value;
    if (!strcasecmp(ev->header_key, "Location")) {
        if (d->location || strlen(v) > 3072 || !online_redirect_allowed(v)) d->bad_header = true;
        else d->location = strdup(v);
    } else if (!strcasecmp(ev->header_key, "Content-Range")) {
        if (d->range[0] || strlen(v) >= sizeof(d->range)) d->bad_header = true;
        else strcpy(d->range, v);
    } else if (!strcasecmp(ev->header_key, "Content-Encoding") && strcasecmp(v, "identity")) {
        d->bad_header = true;
    }
    return ESP_OK;
}

static void close_download(Download *d) {
    if (d->http) esp_http_client_cleanup(d->http);
    free(d->location);
    *d = (Download){0};
}

// Follow a single GitHub release redirect only. Each hop gets its own TLS
// connection and certificate/hostname verification, including on resume.
static const char *open_download(Download *d, const char *url, bool release, unsigned start) {
    for (unsigned hop = 0; hop < 2; ++hop) {
        const char *stage = !release ? "feed" : hop ? "cdn" : "release";
        progress(stage, 0);
        esp_http_client_config_t config = {
            .url = url, .crt_bundle_attach = esp_crt_bundle_attach,
            .transport_type = HTTP_TRANSPORT_OVER_SSL, .disable_auto_redirect = true,
            .timeout_ms = 20000, .buffer_size = 4096, .buffer_size_tx = 4096,
            .event_handler = header_event, .user_data = d,
            .user_agent = "Cyber-Aquarium-OTA"
        };
        d->http = esp_http_client_init(&config);
        if (!d->http) return "memory";
        if (esp_http_client_set_header(d->http, "Accept-Encoding", "identity") != ESP_OK)
            return "network";
        if (start) {
            char range[40];
            snprintf(range, sizeof(range), "bytes=%u-", start);
            if (esp_http_client_set_header(d->http, "Range", range) != ESP_OK) return "range";
        }
        if (esp_http_client_open(d->http, 0) != ESP_OK) return connection_error(d->http);
        d->length = esp_http_client_fetch_headers(d->http);
        d->code = esp_http_client_get_status_code(d->http);
        progress(stage, d->code);
        if (d->length < 0) return "headers";
        if (d->code == 404) return release ? "missing" : "unpublished";
        if (d->code == 429 || d->code >= 500) return "service";
        if (d->bad_header) return "response";
        if (d->code == 200 || (start && d->code == 206)) return NULL;
        if (!release || hop || !d->location ||
            (d->code != 302 && d->code != 307 && d->code != 303)) return "response";
        esp_http_client_cleanup(d->http);
        d->http = NULL;
        url = d->location;
        d->range[0] = 0;
    }
    return "network";
}

// lwIP advances to the next server after a receive timeout (15 seconds).
// Allow the startup jitter, DNS lookups and two full failovers. Only the
// OTA worker waits here. Playback, battery sampling and the web UI stay live.
static const char *sync_clock(void) {
    if (time(NULL) >= CLOCK_MIN_EPOCH) return NULL;
    progress("clock", 0);
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(3,
        ESP_SNTP_SERVER_LIST("ntp.aliyun.com", "ntp.tencent.com", "pool.ntp.org"));
    esp_err_t result = esp_netif_sntp_init(&config);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "SNTP init failed: %s", esp_err_to_name(result));
        return "clock_init";
    }
    result = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(CLOCK_WAIT_MS));
    esp_netif_sntp_deinit();
    if (!local_connected()) return "offline";
    if (result != ESP_OK) return "clock";
    return time(NULL) >= CLOCK_MIN_EPOCH ? NULL : "clock_invalid";
}

static const char *check_feed(OnlineOffer *offer) {
    if (!local_connected()) return "offline";
    const char *clock_error = sync_clock();
    if (clock_error) return clock_error;
    if (device_stopping()) return "offline";
    Download d = {0};
    const char *error = open_download(&d, FEED_URL, false, 0);
    if (!error && d.length > FEED_LIMIT) error = "manifest";
    char *data = error ? NULL : malloc(FEED_LIMIT+1);
    if (!data && !error) error = "memory";
    unsigned used = 0;
    while (!error && used <= FEED_LIMIT) {
        int n = esp_http_client_read(d.http, data+used, FEED_LIMIT+1-used);
        if (n < 0 || device_stopping()) error = "interrupted";
        if (n <= 0) break;
        used += (unsigned)n;
        if (d.length && used == d.length) break;
    }
    if (!error && used > FEED_LIMIT) error = "manifest";
    if (!error && !esp_http_client_is_complete_data_received(d.http)) error = "interrupted";
    close_download(&d);
    if (!error) error = online_select(data, used, selector, offer);
    free(data);
    return error;
}

static bool read_block(void *ctx, uint8_t *buf, size_t bytes) {
    Download *d = ctx;
    while (bytes) {
        int n = esp_http_client_read(d->http, (char *)buf, (int)bytes);
        if (n <= 0 || device_stopping()) return false;
        bytes -= (size_t)n;
        buf += n;
        received += (unsigned)n;
    }
    return true;
}

static uint32_t resume_at(const OnlineOffer *offer) {
    OtaCheckpoint cp;
    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    if (slot && checkpoint_read(&cp) && cp.slot == slot->address && cp.role == 1 &&
        cp.length == offer->bytes && !memcmp(cp.version, offer->version, 32) &&
        !memcmp(cp.digest, offer->prefix+44, 32)) return cp.offset;
    return 0;
}

static const char *download_app(const OnlineOffer *offer) {
    char url[192];
    snprintf(url, sizeof(url), RELEASE_ROOT "v%s/tank-%s.aq", offer->version, offer->file_id);
    uint32_t offset = resume_at(offer);
    unsigned first = offset ? (unsigned)offer->prefix_len + offset : 0;
    unsigned total = (unsigned)offer->prefix_len + offer->bytes;
    Download d = {0};
    const char *error = open_download(&d, url, true, first);
    if (!error && d.code == 206) {
        if (d.length != total-first || !online_range_ok(d.range, first, total)) error = "range";
    } else if (!error) {
        // 200 is also valid if the CDN ignored Range. Authenticate the full
        // envelope and restart from zero rather than appending a whole file.
        uint8_t header[APP_PREFIX_MAX];
        offset = 0;
        if (d.length != total || d.range[0]) error = "range";
        else if (!read_block(&d, header, offer->prefix_len)) error = "interrupted";
        else if (memcmp(header, offer->prefix, offer->prefix_len)) error = "changed";
    }
    received = offset;
    if (!error) error = ota_install_remote(offer, offset, read_block, &d);
    close_download(&d);
    return error;
}

static bool update_available(const OnlineOffer *offer) {
    return offer->prefix_len && online_newer(offer->version, esp_app_get_description()->version);
}

static void run(void *unused) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(3000));
        if (!device_is_ready() || device_stopping()) continue;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (state.job == IDLE && state.automatic && strcmp(state.phase, "staged") && local_connected() &&
            !device_maintenance() && !device_stopping() && !battery_ota_blocked(device_battery()) &&
            esp_timer_get_time() >= state.next) state.job = CHECK;
        Job job = state.job;
        char requested[17];
        memcpy(requested, state.offer.file_id, sizeof(requested));
        if (job != IDLE) {
            state.phase = job == INSTALL ? "installing" : "checking";
            state.error = state.stage = NULL;
            state.http_status = 0;
            received = 0;
        }
        xSemaphoreGive(lock);
        if (job == IDLE) continue;

        OnlineOffer offer = {0};
        const char *error = check_feed(&offer);
        if (job == INSTALL && !error) {
            if (!update_available(&offer) || strcmp(requested, offer.file_id)) error = "changed";
            else if (!(error = local_ota_begin())) {
                error = download_app(&offer);
                local_web_end();
            }
        }
        xSemaphoreTake(lock, portMAX_DELAY);
        state.offer = error ? (OnlineOffer){0} : offer;
        state.checked = esp_timer_get_time();
        unsigned delay = online_recheck_seconds(error, &state.failures);
        state.next = state.checked + (int64_t)delay * 1000000;
        state.job = IDLE;
        state.error = error;
        state.phase = error ? "error" : job == INSTALL ? "staged" :
                      update_available(&offer) ? "available" : offer.prefix_len ? "current" : "unassigned";
        xSemaphoreGive(lock);
    }
}

void online_start(nvs_handle_t store) {
    settings = store;
    if (!load_identity()) return;
    uint8_t automatic = 1;
    nvs_get_u8(store, "ota_auto", &automatic);
    state.automatic = automatic != 0;
    lock = xSemaphoreCreateMutex();
    if (lock && xTaskCreate(run, "online_ota", 12288, NULL, 2, &worker) != pdPASS) {
        vSemaphoreDelete(lock);
        lock = NULL;
    }
}

const char *online_request(const char *command, const char *file_id) {
    if (!lock) return "memory";
    const char *err = NULL;
    bool wake = false;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (state.job != IDLE || device_maintenance() || device_stopping() || !device_is_ready()) err = "busy";
    else if (!strcmp(command, "auto_on") || !strcmp(command, "auto_off")) {
        bool enabled = !strcmp(command, "auto_on");
        if (nvs_set_u8(settings, "ota_auto", enabled) != ESP_OK || nvs_commit(settings) != ESP_OK)
            err = "checkpoint";
        else {
            state.automatic = enabled;
            state.failures = 0;
            if (enabled) state.next = 0;
        }
    } else if (!local_connected()) err = "offline";
    else if (!strcmp(command, "install") || !strcmp(command, "check")) {
        bool install = !strcmp(command, "install");
        if (install && (strcmp(state.phase, "available") || !update_available(&state.offer) ||
                        strcmp(file_id, state.offer.file_id))) err = "changed";
        else if (install && battery_ota_blocked(device_battery())) err = "battery";
        else {
            state.job = install ? INSTALL : CHECK;
            state.phase = install ? "installing" : "checking";
            state.error = state.stage = NULL;
            state.http_status = 0;
            received = 0;
            wake = true;
        }
    } else err = "command";
    xSemaphoreGive(lock);
    if (wake) xTaskNotifyGive(worker);
    return err;
}

void online_status(cJSON *obj, bool connected) {
    cJSON *o = cJSON_AddObjectToObject(obj, "remote");
    cJSON_AddStringToObject(o, "device_id", device_id);
    cJSON_AddBoolToObject(o, "connected", connected);
    if (!lock) {
        cJSON_AddStringToObject(o, "state", "disabled");
        return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    cJSON_AddStringToObject(o, "state", state.phase);
    cJSON_AddBoolToObject(o, "automatic", state.automatic);
    if (state.error) cJSON_AddStringToObject(o, "error", state.error);
    cJSON_AddBoolToObject(o, "clock_ready", time(NULL) >= CLOCK_MIN_EPOCH);
    if (state.stage) cJSON_AddStringToObject(o, "stage", state.stage);
    if (state.http_status > 0) cJSON_AddNumberToObject(o, "http_status", state.http_status);
    int64_t now = esp_timer_get_time();
    if (state.checked) cJSON_AddNumberToObject(o, "age", (now-state.checked)/1000000);
    if (state.automatic && state.failures && state.job == IDLE) {
        int64_t remaining = state.next - now;
        cJSON_AddNumberToObject(o, "retry_in", remaining > 0 ? (remaining+999999)/1000000 : 0);
    }
    if (state.offer.prefix_len) {
        cJSON_AddStringToObject(o, "version", state.offer.version);
        cJSON_AddStringToObject(o, "offer", state.offer.file_id);
        cJSON_AddStringToObject(o, "notes", state.offer.notes);
        cJSON_AddBoolToObject(o, "targeted", state.offer.prefix[5] == 3);
        cJSON_AddNumberToObject(o, "size", state.offer.bytes);
        cJSON_AddNumberToObject(o, "received", received);
    }
    xSemaphoreGive(lock);
}
