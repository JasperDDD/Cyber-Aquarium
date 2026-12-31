#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { FEED_LIMIT = 16384, FEED_COUNT = 40, TARGET_BYTES = 16, APP_PREFIX_MAX = 81 + 16 + 72 };

typedef struct {
    uint8_t prefix[APP_PREFIX_MAX];
    size_t prefix_len;
    uint32_t bytes;
    char version[32], file_id[17], notes[193];
} OnlineOffer;

// Production uses the public key embedded at build time. Tests use a temporary key.
bool ota_trusted(const uint8_t *data, size_t n, const uint8_t *signature, size_t len);
bool ota_digest(const void *data, size_t n, uint8_t hash[32]);
void online_hex(char *out, const uint8_t *data, size_t n);
// Only schedules a fresh check. A failed installation never reuses consent.
unsigned online_recheck_seconds(const char *error, unsigned *failures);
bool online_newer(const char *next, const char *current);
const char *online_validate_app(const uint8_t *header, size_t n, const uint8_t *target);
const char *online_select(const char *json, size_t n, const uint8_t *target, OnlineOffer *out);
bool online_redirect_allowed(const char *url);
bool online_range_ok(const char *range, unsigned offset, unsigned total);
