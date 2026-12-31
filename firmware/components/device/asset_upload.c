// The caller has verified the manifest signature and quiesced the outputs.
#include "device.h"
#include "tank_assets.h"
#include "local.h"
#include "esp_log.h"

const char *local_install_asset(httpd_req_t *h, const uint8_t *head, uint8_t role,
                                uint32_t length, uint32_t offset) {
    const esp_partition_t *part = tank_asset_partition();
    if (!part) return "partition";
    if (length < 16 || offset >= length || !head[12]) return "header";
    AssetPlan plan;
    if (!tank_asset_plan(role, length, &plan))
        return length > tank_asset_status(role).capacity ? "capacity" : "recovery";
    const char *version = (const char *)head + 12;
    for (unsigned i = 0; i < 31 && version[i]; ++i) {
        unsigned char c = (unsigned char)version[i];
        if (c < 0x20u || c > 0x7Eu) return "header";
    }

    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    static uint8_t block[ASSET_SECTOR];
    uint8_t hash[32];
    const char *error = mbedtls_sha256_starts(&sha, 0) ? "digest" : NULL;
    OtaCheckpoint cp = {0};
    uint32_t destination = part->address + plan.write;
    bool same = checkpoint_read(&cp) && cp.role == role &&
                cp.slot == destination && cp.length == length &&
                !memcmp(cp.digest, head + 44, 32) && !memcmp(cp.version, version, 32);
    if (offset && (!same || offset != cp.offset || offset % OTA_CHECKPOINT_SIZE ||
                   (plan.write == plan.data && tank_asset_status(role).allocated))) error = "offset";
    if (offset && !error) {
        for (uint32_t pos = 0; pos < offset && !error; pos += sizeof(block)) {
            if (esp_partition_read(part, plan.write + pos, block, sizeof(block)) != ESP_OK ||
                mbedtls_sha256_update(&sha, block, sizeof(block))) error = "read";
        }
        if (!error && (!prefix_hash(&sha, hash) || memcmp(hash, cp.prefix, 32))) {
            checkpoint_save(NULL);
            error = "prefix";
        }
    } else if (!error) {
        if (!checkpoint_save(NULL)) error = "checkpoint";
        cp.role = role;
        cp.slot = destination;
        cp.length = length;
        memcpy(cp.version, version, 32);
        memcpy(cp.digest, head + 44, 32);
    }
    if (error) {
        mbedtls_sha256_free(&sha);
        return error;
    }

    // Validate offsets, capacity and the saved prefix before invalidating anything.
    bool staged = plan.write != plan.data;
    bool started = false;
    ESP_LOGI("update", "receiving role %u v%s at %u of %u (%s)",
             role, version, (unsigned)offset, (unsigned)length, staged ? "staged" : "in place");
    while (offset < length && !error) {
        size_t n = length - offset < sizeof(block) ? length - offset : sizeof(block);
        if (!ota_read_exact(h, block, n)) error = "interrupted";
        else if (device_battery_low()) error = "battery";
        else if (mbedtls_sha256_update(&sha, block, n)) error = "digest";
        if (error) break;
        // A connection lost before the first data block must not invalidate a live asset.
        if (!started) {
            if (!staged) local_asset_prepare(role);
            if (!tank_asset_begin(role, &plan)) {
                error = "write";
                break;
            }
            started = true;
        }
        if (esp_partition_erase_range(part, plan.write + offset, ASSET_SECTOR) != ESP_OK ||
            esp_partition_write(part, plan.write + offset, block, n) != ESP_OK)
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

    if (device_battery_low()) return "battery";
    if (device_stopping()) return "commit";

    AssetHeader hdr;
    asset_header_fill(&hdr, role, length, version, hash, NULL);
    if (mbedtls_sha256((const uint8_t *)&hdr, ASSET_HEADER_SIGN_BYTES, hdr.header_sha, 0) != 0)
        return "digest";
    const uint8_t *candidate = tank_asset_candidate(&plan, &hdr);
    if (!candidate) {
        checkpoint_save(NULL);
        return "digest";
    }
    if (staged) local_asset_prepare(role);
    if (!local_asset_validate(role, candidate, length)) {
        checkpoint_save(NULL);
        if (staged) local_asset_reload(role);
        return "image";
    }
    if (device_battery_low() || device_stopping()) {
        if (staged) local_asset_reload(role);
        return "battery";
    }
    if (!tank_asset_commit(&hdr, &plan)) return "recovery";
    if (!checkpoint_save(NULL)) ESP_LOGW("update", "stale checkpoint after asset commit");
    if (!local_asset_reload(role)) return "image";
    ESP_LOGI("update", "verified & applied role %u v%s (%u B)", role, version, (unsigned)length);
    return NULL;
}
