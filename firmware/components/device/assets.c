// Zero-copy ESP32-S3 Flash MMU mounting for decoupled "reef" and "bgm" asset partitions.
#include "tank_assets.h"
#include "esp_log.h"
#include "mbedtls/sha256.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "assets";

typedef struct {
    const esp_partition_t       *part;
    esp_partition_mmap_handle_t  handle;
    const void                  *mapped;
    TankAssetInfo                info;
} MountedAsset;

static MountedAsset g_assets[2]; /* 0 = reef (role 3), 1 = bgm (role 4) */

static int role_index(uint8_t role) {
    if (role == ASSET_ROLE_REEF) return 0;
    if (role == ASSET_ROLE_BGM)  return 1;
    return -1;
}

const esp_partition_t *tank_asset_partition(uint8_t role) {
    if (role == ASSET_ROLE_REEF)
        return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                        (esp_partition_subtype_t)ASSET_SUBTYPE_REEF, "reef");
    if (role == ASSET_ROLE_BGM)
        return esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                        (esp_partition_subtype_t)ASSET_SUBTYPE_BGM, "bgm");
    return NULL;
}

void tank_asset_unmap(uint8_t role) {
    int idx = role_index(role);
    if (idx < 0) return;
    MountedAsset *m = &g_assets[idx];
    if (m->mapped) {
        esp_partition_munmap(m->handle);
        m->mapped = NULL;
        m->handle = 0;
    }
    m->info.valid = false;
    m->info.bytes = 0;
    m->info.version[0] = '\0';
    m->info.sha_short[0] = '\0';
}

bool tank_asset_mount(uint8_t role, const uint8_t **out_data, size_t *out_size,
                      TankAssetInfo *out_info) {
    if (out_data) *out_data = NULL;
    if (out_size) *out_size = 0;
    int idx = role_index(role);
    if (idx < 0) return false;
    tank_asset_unmap(role);

    MountedAsset *m = &g_assets[idx];
    const esp_partition_t *part = tank_asset_partition(role);
    m->part = part;
    memset(&m->info, 0, sizeof(m->info));
    if (!part || part->size <= ASSET_PAYLOAD_OFFSET) {
        ESP_LOGW(TAG, "asset role=%u partition missing", (unsigned)role);
        if (out_info) *out_info = m->info;
        return false;
    }
    m->info.present = true;
    m->info.capacity = part->size - ASSET_PAYLOAD_OFFSET;

    AssetHeader hdr;
    if (esp_partition_read(part, 0, &hdr, sizeof(hdr)) != ESP_OK) {
        ESP_LOGW(TAG, "%s header read failed", part->label);
        if (out_info) *out_info = m->info;
        return false;
    }
    uint8_t hsha[32];
    if (mbedtls_sha256((const uint8_t *)&hdr, ASSET_HEADER_SIGN_BYTES, hsha, 0) != 0 ||
        !asset_header_valid(&hdr, role, m->info.capacity, hsha)) {
        ESP_LOGW(TAG, "%s partition has no valid AQA1 header (recovery/empty)", part->label);
        if (out_info) *out_info = m->info;
        return false;
    }

    const void *ptr = NULL;
    esp_partition_mmap_handle_t handle = 0;
    esp_err_t err = esp_partition_mmap(part, 0, ASSET_PAYLOAD_OFFSET + hdr.size,
                                       ESP_PARTITION_MMAP_DATA, &ptr, &handle);
    if (err != ESP_OK || !ptr) {
        ESP_LOGE(TAG, "%s mmap failed (%u bytes): %s", part->label,
                 (unsigned)hdr.size, esp_err_to_name(err));
        if (out_info) *out_info = m->info;
        return false;
    }

    m->mapped = ptr;
    m->handle = handle;
    m->info.valid = true;
    m->info.bytes = hdr.size;
    memcpy(m->info.version, hdr.version, sizeof(m->info.version));
    for (unsigned i = 0; i < 8; ++i)
        snprintf(m->info.sha_short + i * 2, 3, "%02x", hdr.sha256[i]);

    if (out_data) *out_data = (const uint8_t *)ptr + ASSET_PAYLOAD_OFFSET;
    if (out_size) *out_size = hdr.size;
    if (out_info) *out_info = m->info;
    ESP_LOGI(TAG, "mounted %s v%s (%u / %u B, sha=%s)", part->label, m->info.version,
             (unsigned)m->info.bytes, (unsigned)m->info.capacity, m->info.sha_short);
    return true;
}

void tank_asset_set_parsed(uint8_t role, bool parsed_ok) {
    int idx = role_index(role);
    if (idx < 0) return;
    if (!parsed_ok) {
        tank_asset_unmap(role);
    } else {
        g_assets[idx].info.valid = true;
    }
}

TankAssetInfo tank_asset_status(uint8_t role) {
    int idx = role_index(role);
    if (idx < 0) return (TankAssetInfo){0};
    if (!g_assets[idx].info.present) {
        const esp_partition_t *part = tank_asset_partition(role);
        if (part && part->size > ASSET_PAYLOAD_OFFSET) {
            g_assets[idx].part = part;
            g_assets[idx].info.present = true;
            g_assets[idx].info.capacity = part->size - ASSET_PAYLOAD_OFFSET;
        }
    }
    return g_assets[idx].info;
}
