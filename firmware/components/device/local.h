#pragma once
#include "esp_http_server.h"
#include "esp_netif.h"
#include "battery.h"

BatteryStatus device_battery(void);

void local_radio(esp_netif_t *sta, const uint8_t *mac);
bool local_start(void);
void local_poll(void);
void local_print_access(void);
void local_log_status(void);
const char *local_install(httpd_req_t *req, uint8_t *out_role, bool *out_applied);
void local_asset_prepare(uint8_t role);
bool local_asset_reload(uint8_t role);

// Only complete erase sectors are reusable. This is an application byte offset,
// independent of the variable-size signed envelope.
#define OTA_CHECKPOINT_SIZE (32u * 1024u)
typedef struct {
    uint32_t slot, length, offset;
    uint8_t digest[32], prefix[32];
    char version[32];
} OtaCheckpoint;
bool checkpoint_read(OtaCheckpoint *cp);
bool checkpoint_save(const OtaCheckpoint *cp);
