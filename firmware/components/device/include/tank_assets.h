#pragma once
// One shared, sector-aligned arena. Two independent AQA2 headers and a
// redo record occupy the first three sectors. No offsets from the network.
// reef grows upwards, bgm downwards. Neither ever needs to move its peer.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    ASSET_ROLE_APP  = 1u,
    ASSET_ROLE_REEF = 3u,
    ASSET_ROLE_BGM  = 4u,

    ASSET_SUBTYPE_POOL = 0x06u,
    ASSET_POOL_ADDRESS = 0x410000u,
    ASSET_POOL_SIZE = 0xbf0000u,
    ASSET_SECTOR = 4096u,
    ASSET_JOURNAL = 2u * ASSET_SECTOR,
    ASSET_DATA = 3u * ASSET_SECTOR,
    ASSET_CAPACITY = ASSET_POOL_SIZE - ASSET_DATA,
    ASSET_HEADER_SIGN_BYTES = 76u,
    ASSET_HEADER_SIZE = 108u,
};

typedef struct __attribute__((packed)) {
    char     magic[4];       /* "AQA2" */
    uint8_t  kind;           /* ASSET_ROLE_REEF (3) or ASSET_ROLE_BGM (4) */
    uint8_t  flags;          /* 0 */
    uint16_t reserved;       /* 0 */
    uint32_t size;           /* exact byte size, excluding sector padding */
    char     version[32];    /* NUL-terminated ASCII version/tag */
    uint8_t  sha256[32];     /* SHA-256 of payload[0..size) */
    uint8_t  header_sha[32]; /* SHA-256 of bytes [0..76) of this struct */
} AssetHeader;

_Static_assert(sizeof(AssetHeader) == ASSET_HEADER_SIZE, "AssetHeader must be 108 bytes");

typedef struct {
    bool     present;        /* partition exists in partition table */
    bool     valid;          /* AQA2 header valid & payload parsed */
    uint32_t bytes;          /* active payload size */
    uint32_t capacity;       /* maximum replacement, including current allocation */
    uint32_t allocated;      /* occupied whole sectors, even if parsing failed */
    uint32_t staged_max;     /* largest replacement that can keep old data during reception */
    char     version[32];    /* committed version string */
    char     sha_short[17];  /* first 8 bytes of payload SHA-256 as lowercase hex */
} TankAssetInfo;

typedef struct {
    uint32_t header, data, write, span;
} AssetPlan;

static inline uint32_t asset_span(uint32_t bytes) {
    return (bytes + ASSET_SECTOR - 1u) & ~(ASSET_SECTOR - 1u);
}

static inline uint32_t asset_stage_limit(uint32_t capacity, uint32_t own) {
    if (!own || own > capacity) return 0;
    uint32_t free_bytes = capacity - own;
    uint32_t half = (capacity / 2u) & ~(ASSET_SECTOR - 1u);
    return free_bytes < half ? free_bytes : half;
}

// The temporary copy sits next to the peer. It must overlap neither the
// previous image nor the final destination. On replay only peer is needed.
static inline bool asset_plan(AssetPlan *p, uint8_t role, uint32_t bytes,
                              uint32_t own, uint32_t peer) {
    if (!p || (role != ASSET_ROLE_REEF && role != ASSET_ROLE_BGM) ||
        bytes < 16 || bytes > ASSET_CAPACITY || peer > ASSET_CAPACITY || own > ASSET_CAPACITY)
        return false;
    uint32_t capacity = ASSET_CAPACITY - asset_span(peer);
    if (own > capacity || bytes > capacity) return false;
    bool reef = role == ASSET_ROLE_REEF;
    p->span = asset_span(bytes);
    p->header = reef ? 0 : ASSET_SECTOR;
    p->data = reef ? ASSET_DATA : ASSET_POOL_SIZE - p->span;
    p->write = p->data;
    if (p->span <= asset_stage_limit(capacity, asset_span(own)))
        p->write = reef ? ASSET_DATA + capacity - p->span : ASSET_POOL_SIZE - capacity;
    return true;
}

/* Freestanding header sanity check (caller supplies SHA-256 of hdr[0..76]). */
static inline bool asset_header_valid(const AssetHeader *hdr, uint8_t expected_kind,
                                      uint32_t max_payload, const uint8_t computed_hdr_sha[32]) {
    if (!hdr || !computed_hdr_sha ||
        (expected_kind != ASSET_ROLE_REEF && expected_kind != ASSET_ROLE_BGM)) return false;
    if (memcmp(hdr->magic, "AQA2", 4) != 0) return false;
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
    memcpy(hdr->magic, "AQA2", 4);
    hdr->kind = kind;
    hdr->size = size;
    memcpy(hdr->version, version, 31);
    hdr->version[31] = '\0';
    memcpy(hdr->sha256, payload_sha, 32);
    if (hdr_sha) memcpy(hdr->header_sha, hdr_sha, 32);
}

#ifdef ESP_PLATFORM
#include "esp_partition.h"

bool tank_assets_init(void);
const esp_partition_t *tank_asset_partition(void);
bool tank_asset_plan(uint8_t role, uint32_t length, AssetPlan *plan);
bool tank_asset_begin(uint8_t role, const AssetPlan *plan);
bool tank_asset_committed(uint8_t role, uint32_t size, const char version[32], const uint8_t sha[32]);
bool tank_asset_commit(const AssetHeader *header, const AssetPlan *plan);
const uint8_t *tank_asset_candidate(const AssetPlan *plan, const AssetHeader *header);
bool tank_asset_mount(uint8_t role, const uint8_t **out_data, size_t *out_size,
                      TankAssetInfo *out_info);
void tank_asset_unmap(uint8_t role);
TankAssetInfo tank_asset_status(uint8_t role);
void tank_asset_set_parsed(uint8_t role, bool parsed_ok);
#endif
