#pragma once
#include "esp_http_server.h"
#include "esp_netif.h"
#include "battery.h"
#include "mbedtls/sha256.h"

BatteryStatus device_battery(void);

void local_radio(esp_netif_t *sta, const uint8_t *mac);
bool local_start(void);
void local_poll(void);
void local_print_access(void);
void local_log_status(void);
const char *local_install(httpd_req_t *req, uint8_t *out_role, bool *out_applied);
void local_asset_prepare(uint8_t role);
bool local_asset_reload(uint8_t role);
bool local_asset_validate(uint8_t role, const uint8_t *data, size_t size);

bool ota_read_exact(httpd_req_t *req, uint8_t *buf, size_t size);
const char *local_install_asset(httpd_req_t *req, const uint8_t *head, uint8_t role,
                                uint32_t length, uint32_t offset);

static inline bool prefix_hash(const mbedtls_sha256_context *sha, uint8_t out[32]) {
    mbedtls_sha256_context copy;
    mbedtls_sha256_init(&copy);
    mbedtls_sha256_clone(&copy, sha);
    bool ok = mbedtls_sha256_finish(&copy, out) == 0;
    mbedtls_sha256_free(&copy);
    return ok;
}

// Only complete erase sectors are reusable. This is a payload byte offset,
// independent of the variable-size signed envelope.
#define OTA_CHECKPOINT_SIZE (32u * 1024u)
typedef struct {
    uint32_t slot, length, offset, role;
    uint8_t digest[32], prefix[32];
    char version[32];
} OtaCheckpoint;
bool checkpoint_read(OtaCheckpoint *cp);
bool checkpoint_save(const OtaCheckpoint *cp);
