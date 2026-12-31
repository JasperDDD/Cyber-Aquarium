// Outbound-only updater. Neither the LAN caller nor the signed feed supplies URLs.
#include "device.h"
#include "local.h"
#include "online.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_mac.h"
#include "esp_netif_sntp.h"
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
#define CHECK_INTERVAL_US (6LL * 3600 * 1000000)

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
    const char *phase, *error;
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
        esp_http_client_config_t config = {
            .url = url, .crt_bundle_attach = esp_crt_bundle_attach,
            .transport_type = HTTP_TRANSPORT_OVER_SSL, .disable_auto_redirect = true,
            .timeout_ms = 12000, .buffer_size = 4096, .buffer_size_tx = 4096,
            .event_handler = header_event, .user_data = d,
            .user_agent = "Cyber-Aquarium-OTA"
        };
        d->http = esp_http_client_init(&config);
        if (!d->http) return "network";
        if (esp_http_client_set_header(d->http, "Accept-Encoding", "identity") != ESP_OK)
            return "network";
        if (start) {
            char range[40];
            snprintf(range, sizeof(range), "bytes=%u-", start);
            if (esp_http_client_set_header(d->http, "Range", range) != ESP_OK) return "range";
        }
        if (esp_http_client_open(d->http, 0) != ESP_OK) return "network";
        d->length = esp_http_client_fetch_headers(d->http);
        d->code = esp_http_client_get_status_code(d->http);
        if (d->length < 0 || d->bad_header) return "network";
        if (d->code == 200 || (start && d->code == 206)) return NULL;
        if (d->code == 404) return release ? "missing" : "unpublished";
        if (!release || hop || !d->location ||
            (d->code != 302 && d->code != 307 && d->code != 303)) return "network";
        esp_http_client_cleanup(d->http);
        d->http = NULL;
        url = d->location;
        d->range[0] = 0;
    }
    return "network";
}

static const char *check_feed(OnlineOffer *offer) {
    if (!local_connected()) return "offline";
    // A cold start has no trustworthy wall clock for certificate validation.
    if (time(NULL) < 1704067200) {
        esp_sntp_config_t clock = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        if (esp_netif_sntp_init(&clock) != ESP_OK) return "clock";
        esp_err_t result = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(12000));
        esp_netif_sntp_deinit();
        if (result != ESP_OK || time(NULL) < 1704067200) return "clock";
    }
    Download d = {0};
    const char *error = open_download(&d, FEED_URL, false, 0);
    if (!error && d.length > FEED_LIMIT) error = "manifest";
    char *data = error ? NULL : malloc(FEED_LIMIT+1);
    if (!data && !error) error = "memory";
    unsigned used = 0;
    while (!error && used <= FEED_LIMIT) {
        int n = esp_http_client_read(d.http, data+used, FEED_LIMIT+1-used);
        if (n < 0 || device_stopping()) error = "network";
        if (n <= 0) break;
        used += (unsigned)n;
        if (d.length && used == d.length) break;
    }
    if (!error && (!esp_http_client_is_complete_data_received(d.http) || used > FEED_LIMIT))
        error = "manifest";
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
        if (state.job == IDLE && state.automatic && local_connected() &&
            !device_maintenance() && !device_stopping() && !battery_ota_blocked(device_battery()) &&
            esp_timer_get_time() >= state.next) state.job = CHECK;
        Job job = state.job;
        char requested[17];
        memcpy(requested, state.offer.file_id, sizeof(requested));
        if (job != IDLE) {
            state.phase = job == INSTALL ? "installing" : "checking";
            state.error = NULL;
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
        state.next = state.checked + CHECK_INTERVAL_US;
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
            state.error = NULL;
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
    if (state.checked) cJSON_AddNumberToObject(o, "age", (esp_timer_get_time()-state.checked)/1000000);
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
