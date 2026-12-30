#pragma once
/*
 * Decoupled Flash Asset Partition Format ("AQA1")
 * ===============================================
 * Each custom data partition (reef: subtype 0x80, bgm: subtype 0x81) stores:
 *   - Offset 0x0000 .. 0x0FFF (4 KiB Sector 0): AssetHeader (108 bytes + 0xFF pad)
 *     Written LAST only after full ECDSA P-256 + SHA-256 verification!
 *     Erased FIRST when starting a new upload, so mid-transfer power loss can
 *     never present partial/corrupt bytes as valid.
 *   - Offset 0x1000 .. 0x1000 + size - 1: raw payload (AQD6 reef.rle or AQB1 bgm.qoa)
 *     Zero-copy memory-mapped via esp_partition_mmap into ESP32-S3 DROM.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    ASSET_ROLE_APP  = 1u,
    ASSET_ROLE_REEF = 3u,
    ASSET_ROLE_BGM  = 4u,

    ASSET_SUBTYPE_REEF = 0x80u,
    ASSET_SUBTYPE_BGM  = 0x81u,

    ASSET_PAYLOAD_OFFSET = 4096u,
    ASSET_HEADER_SIGN_BYTES = 76u,
    ASSET_HEADER_SIZE = 108u,
};

typedef struct __attribute__((packed)) {
    char     magic[4];       /* "AQA1" */
    uint8_t  kind;           /* ASSET_ROLE_REEF (3) or ASSET_ROLE_BGM (4) */
    uint8_t  flags;          /* 0 */
    uint16_t reserved;       /* 0 */
    uint32_t size;           /* exact byte size of payload at offset 4096 */
    char     version[32];    /* NUL-terminated ASCII version/tag */
    uint8_t  sha256[32];     /* SHA-256 of payload[0..size) */
    uint8_t  header_sha[32]; /* SHA-256 of bytes [0..76) of this struct */
} AssetHeader;

_Static_assert(sizeof(AssetHeader) == ASSET_HEADER_SIZE, "AssetHeader must be 108 bytes");

typedef struct {
    bool     present;        /* partition exists in partition table */
    bool     valid;          /* AQA1 header valid & payload parsed */
    uint32_t bytes;          /* active payload size */
    uint32_t capacity;       /* max payload size (part->size - 4096) */
    char     version[32];    /* committed version string */
    char     sha_short[17];  /* first 8 bytes of payload SHA-256 as lowercase hex */
} TankAssetInfo;

/* Freestanding header sanity check (caller supplies SHA-256 of hdr[0..76]). */
static inline bool asset_header_valid(const AssetHeader *hdr, uint8_t expected_kind,
                                      uint32_t max_payload, const uint8_t computed_hdr_sha[32]) {
    if (!hdr || !computed_hdr_sha) return false;
    if (memcmp(hdr->magic, "AQA1", 4) != 0) return false;
    if (hdr->kind != expected_kind || hdr->flags != 0u || hdr->reserved != 0u) return false;
    if (hdr->size < 16u || hdr->size > max_payload) return false;
    if (hdr->version[0] == '\0' || hdr->version[31] != '\0') return false;
    for (unsigned i = 0; i < 31 && hdr->version[i]; ++i) {
        unsigned char c = (unsigned char)hdr->version[i];
        if (c < 0x20u || c > 0x7Eu) return false;
    }
    if (memcmp(hdr->header_sha, computed_hdr_sha, 32) != 0) return false;
    return true;
}

static inline void asset_header_fill(AssetHeader *hdr, uint8_t kind, uint32_t size,
                                     const char version[32], const uint8_t payload_sha[32],
                                     const uint8_t hdr_sha[32]) {
    memset(hdr, 0, sizeof(*hdr));
    memcpy(hdr->magic, "AQA1", 4);
    hdr->kind = kind;
    hdr->size = size;
    memcpy(hdr->version, version, 31);
    hdr->version[31] = '\0';
    memcpy(hdr->sha256, payload_sha, 32);
    if (hdr_sha) memcpy(hdr->header_sha, hdr_sha, 32);
}

#ifdef ESP_PLATFORM
#include "esp_partition.h"

const esp_partition_t *tank_asset_partition(uint8_t role);
bool tank_asset_mount(uint8_t role, const uint8_t **out_data, size_t *out_size,
                      TankAssetInfo *out_info);
void tank_asset_unmap(uint8_t role);
TankAssetInfo tank_asset_status(uint8_t role);
void tank_asset_set_parsed(uint8_t role, bool parsed_ok);
#endif
