// One signed envelope: 80-byte manifest | DER length | DER signature | application.
// Local builds embed the P-256 public key. The legacy HTTPS client uses its USB-provisioned key.
#include "device.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_wifi.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include <string.h>
#include <stdio.h>

#ifdef AQUARIUM_LOCAL_OTA
#include "local.h"
#include "tank_assets.h"
extern const uint8_t pub_start[] asm("_binary_aq_pub_start");
extern const uint8_t pub_end[] asm("_binary_aq_pub_end");
typedef httpd_req_t *stream_t;
static int receive(stream_t h, uint8_t *buf, size_t n) {
    return httpd_req_recv(h, (char *)buf, n);
}
#else
static const char *TAG = "update";
typedef esp_http_client_handle_t stream_t;
static int receive(stream_t h, uint8_t *buf, size_t n) {
    return esp_http_client_read(h, (char *)buf, n);
}
#endif
static bool newer(const char *next, const char *current) {
    unsigned a[3], b[3];
    char tail;
    if (sscanf(next, "%u.%u.%u%c", &a[0], &a[1], &a[2], &tail) != 3 ||
        sscanf(current, "%u.%u.%u%c", &b[0], &b[1], &b[2], &tail) != 3)
        return false;
    for (int i = 0; i < 3; i++)
        if (a[i] != b[i])
            return a[i] > b[i];
    return false;
}
static bool read_exact(stream_t h, uint8_t *buf, size_t n) {
    while (n) {
        int r = receive(h, buf, n);
        if (r <= 0 || device_stopping())
            return false;
        n -= r;
        buf += r;
    }
    return true;
}
static bool verify(const uint8_t *header, const uint8_t *sig, int len, const uint8_t *key) {
    uint8_t hash[32];
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool valid = mbedtls_pk_parse_public_key(&pk, key, 91) == 0 &&
                 mbedtls_pk_can_do(&pk, MBEDTLS_PK_ECDSA) && mbedtls_pk_get_bitlen(&pk) == 256 &&
                 mbedtls_sha256(header, 80, hash, 0) == 0 &&
                 mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), sig, len) == 0;
    mbedtls_pk_free(&pk);
    return valid;
}
#ifdef AQUARIUM_LOCAL_OTA
static bool prefix_hash(const mbedtls_sha256_context *sha, uint8_t out[32]) {
    mbedtls_sha256_context copy;
    mbedtls_sha256_init(&copy);
    mbedtls_sha256_clone(&copy, sha);
    bool ok = mbedtls_sha256_finish(&copy, out) == 0;
    mbedtls_sha256_free(&copy);
    return ok;
}
#endif

#ifdef AQUARIUM_LOCAL_OTA
static const char *install_asset(stream_t h, const uint8_t *head, uint8_t role,
                                 uint32_t length, uint32_t offset) {
    const esp_partition_t *part = tank_asset_partition(role);
    if (!part || part->size <= ASSET_PAYLOAD_OFFSET) return "partition";
    const uint32_t max_payload = part->size - ASSET_PAYLOAD_OFFSET;
    const char *version = (const char *)head + 12;
    if (length < 16 || length > max_payload || offset >= length || !version[0]) return "header";
    for (unsigned i = 0; i < 31 && version[i]; ++i) {
        unsigned char c = (unsigned char)version[i];
        if (c < 0x20u || c > 0x7Eu) return "header";
    }

    local_asset_prepare(role);

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    static uint8_t block[4096];
    uint8_t hash[32];
    const char *error = mbedtls_sha256_starts(&sha, 0) ? "digest" : NULL;
    OtaCheckpoint cp = {0};
    bool same = checkpoint_read(&cp) && cp.slot == part->address && cp.length == length &&
                !memcmp(cp.digest, head + 44, 32) && !memcmp(cp.version, version, 32);
    if (offset != (same ? cp.offset : 0)) error = "offset";
    if (offset && !error) {
        for (uint32_t pos = 0; pos < offset && !error; pos += sizeof(block)) {
            if (esp_partition_read(part, ASSET_PAYLOAD_OFFSET + pos, block, sizeof(block)) != ESP_OK ||
                mbedtls_sha256_update(&sha, block, sizeof(block))) error = "read";
        }
        if (!error && (!prefix_hash(&sha, hash) || memcmp(hash, cp.prefix, 32))) {
            checkpoint_save(NULL);
            error = "prefix";
        }
    } else if (!error) {
        if (!checkpoint_save(NULL)) error = "checkpoint";
        else if (esp_partition_erase_range(part, 0, ASSET_PAYLOAD_OFFSET) != ESP_OK) error = "write";
        cp.slot = part->address;
        cp.length = length;
        memcpy(cp.version, version, 32);
        memcpy(cp.digest, head + 44, 32);
    }
    if (error) {
        mbedtls_sha256_free(&sha);
        return error;
    }

    ESP_LOGI("update", "receiving asset %s v%s at %u of %u",
             part->label, version, (unsigned)offset, (unsigned)length);
    while (offset < length && !error) {
        size_t n = length - offset < sizeof(block) ? length - offset : sizeof(block);
        if (!read_exact(h, block, n)) error = "interrupted";
        else if (device_battery_low()) error = "battery";
        else if (mbedtls_sha256_update(&sha, block, n)) error = "digest";
        else if ((offset & 4095u) == 0u &&
                 esp_partition_erase_range(part, ASSET_PAYLOAD_OFFSET + offset, 4096u) != ESP_OK)
            error = "write";
        else if (esp_partition_write(part, ASSET_PAYLOAD_OFFSET + offset, block, n) != ESP_OK)
            error = "write";
        if (error) break;
        offset += (uint32_t)n;
        if (offset < length && offset % OTA_CHECKPOINT_SIZE == 0) {
            cp.offset = offset;
            if (!prefix_hash(&sha, cp.prefix) || !checkpoint_save(&cp)) error = "checkpoint";
        }
    }
    if (!error && (mbedtls_sha256_finish(&sha, hash) || memcmp(hash, head + 44, 32)))
        error = "digest";
    mbedtls_sha256_free(&sha);
    if (error) {
        if (!strcmp(error, "digest")) checkpoint_save(NULL);
        return error;
    }

    uint8_t magic[4] = {0};
    if (esp_partition_read(part, ASSET_PAYLOAD_OFFSET, magic, 4) != ESP_OK) return "image";
    bool magic_ok = (role == ASSET_ROLE_REEF)
                    ? (!memcmp(magic, "AQD6", 4) || !memcmp(magic, "AQD5", 4) || !memcmp(magic, "AQD4", 4))
                    : (!memcmp(magic, "AQB1", 4));
    if (!magic_ok) return "image";
    if (device_battery_low()) return "battery";
    if (device_stopping()) return "commit";

    AssetHeader hdr;
    asset_header_fill(&hdr, role, length, version, hash, NULL);
    if (mbedtls_sha256((const uint8_t *)&hdr, ASSET_HEADER_SIGN_BYTES, hdr.header_sha, 0) != 0 ||
        esp_partition_write(part, 0, &hdr, sizeof(hdr)) != ESP_OK)
        return "commit";
    if (!checkpoint_save(NULL)) ESP_LOGW("update", "stale checkpoint after asset commit");
    if (!local_asset_reload(role)) {
        esp_partition_erase_range(part, 0, ASSET_PAYLOAD_OFFSET);
        return "image";
    }
    ESP_LOGI("update", "verified & applied asset %s v%s (%u B)",
             part->label, version, (unsigned)length);
    return NULL;
}
#endif

static const char *install(stream_t h, const uint8_t *key, int64_t bytes,
                           uint32_t offset, uint8_t *out_role, bool *out_applied) {
    uint8_t head[81], sig[72], hash[32];
    if (out_role) *out_role = 0;
    if (out_applied) *out_applied = false;
    if (bytes < 128 || bytes > (int64_t)0x700000 + 153 ||
        !read_exact(h, head, sizeof(head))) return "header";
    uint32_t length;
    memcpy(&length, head + 8, 4);
    uint8_t role = head[4];
    uint8_t len = head[80];
    const char *version = (const char *)head + 12;
    if (length < 16 || offset >= length ||
        bytes != (int64_t)length - offset + 81 + len ||
        memcmp(head, "AQU1", 4) || head[5] != 1 || head[6] || head[7] || !len ||
        len > sizeof(sig) || head[43]) return "header";
    bool is_asset = false;
#ifdef AQUARIUM_LOCAL_OTA
    if (role == ASSET_ROLE_REEF || role == ASSET_ROLE_BGM) is_asset = true;
#endif
    if (!is_asset && role != 1u) return "role";
    if (!read_exact(h, sig, len) || !verify(head, sig, len, key)) return "signature";
    if (out_role) *out_role = role;

#ifdef AQUARIUM_LOCAL_OTA
    if (is_asset) {
        const char *err = install_asset(h, head, role, length, offset);
        if (!err && out_applied) *out_applied = true;
        return err;
    }
#endif

    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    if (!slot || !running || !boot || slot->address == running->address ||
        boot->address != running->address) return "pending";
    if (length > slot->size || length < 1024) return "header";
    if (!newer(version, esp_app_get_description()->version)) return "version";

    esp_ota_handle_t ota = 0;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    static uint8_t block[4096];
    const char *error = mbedtls_sha256_starts(&sha, 0) ? "digest" : NULL;
#ifdef AQUARIUM_LOCAL_OTA
    OtaCheckpoint cp = {0};
    bool same = checkpoint_read(&cp) && cp.slot == slot->address && cp.length == length &&
                !memcmp(cp.digest, head + 44, 32) && !memcmp(cp.version, version, 32);
    if (offset != (same ? cp.offset : 0)) error = "offset";
    if (offset && !error) {
        // Never trust a client-supplied offset or a deserialized hash context.
        for (uint32_t pos = 0; pos < offset && !error; pos += sizeof(block)) {
            if (esp_partition_read(slot, pos, block, sizeof(block)) != ESP_OK ||
                mbedtls_sha256_update(&sha, block, sizeof(block))) error = "read";
        }
        if (!error && (!prefix_hash(&sha, hash) || memcmp(hash, cp.prefix, 32))) {
            checkpoint_save(NULL);
            error = "prefix";
        }
        if (!error && esp_ota_resume(slot, OTA_WITH_SEQUENTIAL_WRITES, offset, &ota) != ESP_OK)
            error = "begin";
    } else if (!error) {
        if (!checkpoint_save(NULL)) error = "checkpoint";
        cp.slot = slot->address;
        cp.length = length;
        memcpy(cp.version, version, 32);
        memcpy(cp.digest, head + 44, 32);
    }
#endif
    if (!offset && !error && esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &ota) != ESP_OK)
        error = "begin";
    if (error) {
        mbedtls_sha256_free(&sha);
        return error;
    }
    ESP_LOGI("update", "receiving %s at %u of %u", version, (unsigned)offset, (unsigned)length);
    while (offset < length && !error) {
        size_t n = length - offset < sizeof(block) ? length - offset : sizeof(block);
        if (!read_exact(h, block, n)) error = "interrupted";
#ifdef AQUARIUM_LOCAL_OTA
        else if (device_battery_low()) error = "battery";  // preserve the last complete checkpoint
#endif
        else if (mbedtls_sha256_update(&sha, block, n)) error = "digest";
        else if (esp_ota_write(ota, block, n) != ESP_OK) error = "write";
        if (error) break;
        offset += n;
#ifdef AQUARIUM_LOCAL_OTA
        if (offset < length && offset % OTA_CHECKPOINT_SIZE == 0) {
            cp.offset = offset;
            if (!prefix_hash(&sha, cp.prefix) || !checkpoint_save(&cp)) error = "checkpoint";
        }
#endif
    }
    if (!error && (mbedtls_sha256_finish(&sha, hash) || memcmp(hash, head + 44, 32)))
        error = "digest";
    mbedtls_sha256_free(&sha);
    if (error) {
        esp_ota_abort(ota);
#ifdef AQUARIUM_LOCAL_OTA
        if (!strcmp(error, "digest")) checkpoint_save(NULL);
#endif
        return error;
    }
    if (esp_ota_end(ota) != ESP_OK) return "image";
    esp_app_desc_t app;
    if (esp_ota_get_partition_description(slot, &app) != ESP_OK ||
        strncmp(app.project_name, esp_app_get_description()->project_name, sizeof(app.project_name)) ||
        strncmp(app.version, version, sizeof(app.version))) return "image";
#ifdef AQUARIUM_LOCAL_OTA
    if (device_battery_low()) return "battery";
#endif
    if (device_stopping() || esp_ota_set_boot_partition(slot) != ESP_OK) return "commit";
#ifdef AQUARIUM_LOCAL_OTA
    if (!checkpoint_save(NULL)) ESP_LOGW("update", "stale checkpoint after commit");
#endif
    ESP_LOGI("update", "verified %s -> %s", version, slot->label);
    return NULL;
}
#ifdef AQUARIUM_LOCAL_OTA
const char *local_install(httpd_req_t *req, uint8_t *out_role, bool *out_applied) {
    if (pub_end - pub_start != 91) return "key";
    uint32_t offset = 0;
    char raw[9];
    if (httpd_req_get_hdr_value_len(req, "X-OTA-Offset")) {
        if (httpd_req_get_hdr_value_str(req, "X-OTA-Offset", raw, sizeof(raw)) != ESP_OK)
            return "offset";
        for (const char *p = raw; *p; ++p) {
            if (*p < '0' || *p > '9') return "offset";
            offset = offset * 10 + (*p - '0');
        }
    }
    return install(req, pub_start, req->content_len, offset, out_role, out_applied);
}
#else
static void connected(void *ctx, esp_event_base_t base, int32_t id, void *data) {
    xTaskNotifyGive((TaskHandle_t)ctx);
}
void run_update(const UpdateConfig *cfg) {
    esp_event_handler_instance_t handler;
    wifi_config_t wifi = {0};
    memcpy(wifi.sta.ssid, cfg->ssid, sizeof(wifi.sta.ssid));
    memcpy(wifi.sta.password, cfg->password, sizeof(wifi.sta.password));
    wifi.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    esp_http_client_handle_t http = NULL;
    bool sntp = false, staged = false;
    if (esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, connected,
                                            xTaskGetCurrentTaskHandle(), &handler) != ESP_OK)
        return;
    ulTaskNotifyTake(pdTRUE, 0);
    if (esp_wifi_set_config(WIFI_IF_STA, &wifi) != ESP_OK || esp_wifi_connect() != ESP_OK ||
        !ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(15000)))
        goto finish;
    esp_sntp_config_t clock = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    if (esp_netif_sntp_init(&clock) != ESP_OK)
        goto finish;
    sntp = true;
    if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(12000)) != ESP_OK)
        goto finish;
    esp_http_client_config_t hc = {.url = cfg->url,
                                   .crt_bundle_attach = esp_crt_bundle_attach,
                                   .timeout_ms = 8000,
                                   .disable_auto_redirect = true,
                                   .transport_type = HTTP_TRANSPORT_OVER_SSL};
    http = esp_http_client_init(&hc);
    if (http && esp_http_client_open(http, 0) == ESP_OK) {
        int64_t size = esp_http_client_fetch_headers(http);
        staged = esp_http_client_get_status_code(http) == 200 &&
                 install(http, cfg->key, size, 0, NULL, NULL) == NULL;
    }
finish:
    if (http)
        esp_http_client_cleanup(http);
    if (sntp)
        esp_netif_sntp_deinit();
    esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, handler);
    ESP_LOGI(TAG, "%s", staged ? "verified; next manual boot activates update" : "nothing installed");
}
#endif
