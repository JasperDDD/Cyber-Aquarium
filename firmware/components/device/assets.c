// Boot and the single HTTP server task own the index. Output tasks read only
// committed data, and the affected player is quiesced before an OTA write.
#include "tank_assets.h"
#include "esp_log.h"
#include "mbedtls/sha256.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>

static const char *TAG = "assets";
static const esp_partition_t *pool;
static const uint8_t *image;
static esp_partition_mmap_handle_t mapping;
static AssetHeader live[2];
static bool parsed[2], writable;

static int role_index(uint8_t role) {
    return role == ASSET_ROLE_REEF ? 0 : role == ASSET_ROLE_BGM ? 1 : -1;
}

const esp_partition_t *tank_asset_partition(void) {
    return pool;
}

static bool header_ok(const AssetHeader *h, uint8_t role) {
    uint8_t hash[32];
    return !mbedtls_sha256((const uint8_t *)h, ASSET_HEADER_SIGN_BYTES, hash, 0) &&
           asset_header_valid(h, role, ASSET_CAPACITY, hash);
}

static bool payload_ok(uint32_t at, const AssetHeader *h) {
    uint8_t hash[32];
    return at >= ASSET_DATA && at < ASSET_POOL_SIZE && h->size <= ASSET_POOL_SIZE - at &&
           !mbedtls_sha256(image + at, h->size, hash, 0) && !memcmp(hash, h->sha256, 32);
}

bool tank_asset_plan(uint8_t role, uint32_t length, AssetPlan *plan) {
    int i = role_index(role);
    return writable && i >= 0 && asset_plan(plan, role, length, live[i].size, live[1-i].size);
}

static bool matches(uint8_t role, uint32_t size, const AssetPlan *plan) {
    AssetPlan expected;
    return plan && tank_asset_plan(role, size, &expected) &&
           expected.data == plan->data && expected.write == plan->write &&
           expected.span == plan->span && expected.header == plan->header;
}

bool tank_asset_committed(uint8_t role, uint32_t size, const char version[32], const uint8_t sha[32]) {
    int i = role_index(role);
    return i >= 0 && parsed[i] && live[i].size == size &&
           !memcmp(live[i].version, version, 32) && !memcmp(live[i].sha256, sha, 32);
}

static bool clear_index(int i) {
    if (esp_partition_erase_range(pool, i * ASSET_SECTOR, ASSET_SECTOR) != ESP_OK) return false;
    live[i] = (AssetHeader){0};
    parsed[i] = false;
    return true;
}

bool tank_asset_begin(uint8_t role, const AssetPlan *plan) {
    int i = role_index(role);
    return plan && matches(role, plan->span, plan) &&
           (plan->write != plan->data || clear_index(i));
}

const uint8_t *tank_asset_candidate(const AssetPlan *plan, const AssetHeader *h) {
    if (!h || !matches(h->kind, h->size, plan) || !header_ok(h, h->kind)) return NULL;
    return payload_ok(plan->write, h) ? image + plan->write : NULL;
}

static bool publish(const AssetHeader *h, const AssetPlan *plan) {
    int i = role_index(h->kind);
    if (esp_partition_write(pool, plan->header, h, sizeof(*h)) != ESP_OK ||
        memcmp(image + plan->header, h, sizeof(*h))) return false;
    live[i] = *h;
    return true;
}

// An intact journal means the candidate was signed, read back and parsed.
// Its scratch address is determined by the opposite asset alone. Never
// erase that source until the destination and its index have been verified.
static bool promote(const AssetHeader *h, const AssetPlan *plan) {
    static uint8_t page[ASSET_SECTOR];
    int i = role_index(h->kind);
    if (memcmp(&live[i], h, sizeof(*h)) || !payload_ok(plan->data, h)) {
        if (!payload_ok(plan->write, h) || !clear_index(i)) return false;
        for (uint32_t pos = 0; pos < plan->span; pos += ASSET_SECTOR) {
            uint32_t n = h->size - pos < ASSET_SECTOR ? h->size - pos : ASSET_SECTOR;
            memcpy(page, image + plan->write + pos, n);
            if (esp_partition_erase_range(pool, plan->data + pos, ASSET_SECTOR) != ESP_OK ||
                esp_partition_write(pool, plan->data + pos, page, n) != ESP_OK) return false;
            if ((pos / ASSET_SECTOR) % 16 == 0) vTaskDelay(1);
        }
        if (!payload_ok(plan->data, h) || !publish(h, plan)) return false;
    }
    return esp_partition_erase_range(pool, ASSET_JOURNAL, ASSET_SECTOR) == ESP_OK;
}

bool tank_asset_commit(const AssetHeader *h, const AssetPlan *plan) {
    if (!h || !matches(h->kind, h->size, plan) || !header_ok(h, h->kind)) return false;
    // After a flash I/O failure require a reboot to reconcile the journal.
    writable = false;
    if (plan->write == plan->data) {
        writable = publish(h, plan);
    } else if (esp_partition_erase_range(pool, ASSET_JOURNAL, ASSET_SECTOR) == ESP_OK &&
               esp_partition_write(pool, ASSET_JOURNAL, h, sizeof(*h)) == ESP_OK &&
               !memcmp(image + ASSET_JOURNAL, h, sizeof(*h))) {
        writable = promote(h, plan);
    }
    return writable;
}

bool tank_assets_init(void) {
    writable = false;
    const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                    ASSET_SUBTYPE_POOL, "assets");
    if (!part || part->address != ASSET_POOL_ADDRESS || part->size != ASSET_POOL_SIZE)
        return false;
    // One mapping avoids aliases when adjacent allocations share a 64 KiB MMU page.
    const void *ptr = NULL;
    if (esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &ptr, &mapping) != ESP_OK)
        return false;
    image = ptr;
    pool = part;
    for (int i = 0; i < 2; ++i) {
        AssetHeader h;
        memcpy(&h, image + i * ASSET_SECTOR, sizeof(h));
        live[i] = header_ok(&h, i ? ASSET_ROLE_BGM : ASSET_ROLE_REEF) ? h : (AssetHeader){0};
        parsed[i] = false;
    }
    if (asset_span(live[0].size) + asset_span(live[1].size) > ASSET_CAPACITY) {
        ESP_LOGE(TAG, "Overlapping indexes; restore the assets image via USB");
        pool = NULL;
        return false;
    }
    AssetHeader pending;
    memcpy(&pending, image + ASSET_JOURNAL, sizeof(pending));
    int i = role_index(pending.kind);
    if (i >= 0 && header_ok(&pending, pending.kind)) {
        AssetPlan plan;
        ESP_LOGW(TAG, "Recovering interrupted resource commit");
        if (!asset_plan(&plan, pending.kind, pending.size, pending.size, live[1-i].size) ||
            plan.write == plan.data || !promote(&pending, &plan)) return false;
    }
    writable = true;
    return true;
}

void tank_asset_unmap(uint8_t role) {
    // The mapping is shared for the lifetime of the app. Drop only the reader.
    int i = role_index(role);
    if (i >= 0) parsed[i] = false;
}

TankAssetInfo tank_asset_status(uint8_t role) {
    TankAssetInfo info = {0};
    int i = role_index(role);
    if (i < 0 || !pool) return info;
    const AssetHeader *h = &live[i];
    info.present = true;
    info.valid = parsed[i];
    info.allocated = asset_span(h->size);
    info.capacity = ASSET_CAPACITY - asset_span(live[1-i].size);
    info.staged_max = asset_stage_limit(info.capacity, info.allocated);
    info.bytes = h->size;
    memcpy(info.version, h->version, sizeof(info.version));
    for (unsigned j = 0; j < 8; ++j)
        snprintf(info.sha_short + j*2, 3, "%02x", h->sha256[j]);
    return info;
}

bool tank_asset_mount(uint8_t role, const uint8_t **out_data, size_t *out_size,
                      TankAssetInfo *out_info) {
    int i = role_index(role);
    if (out_data) *out_data = NULL;
    if (out_size) *out_size = 0;
    if (i < 0 || !pool) return false;
    const AssetHeader *h = &live[i];
    AssetPlan plan;
    if (!asset_plan(&plan, role, h->size, h->size, live[1-i].size) ||
        !payload_ok(plan.data, h)) return false;
    if (out_data) *out_data = image + plan.data;
    if (out_size) *out_size = h->size;
    if (out_info) *out_info = tank_asset_status(role);
    return true;
}

void tank_asset_set_parsed(uint8_t role, bool ok) {
    int i = role_index(role);
    if (i >= 0) parsed[i] = ok;
}
