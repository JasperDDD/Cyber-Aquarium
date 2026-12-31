// A signed snapshot selects the offer. The actual application has its own
// signature so copying a targeted release to the LAN uploader cannot retarget it.
#include "online_feed.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

unsigned online_recheck_seconds(const char *error, unsigned *failures) {
    static const char *const transient[] = {
        "offline", "clock", "clock_init", "clock_invalid", "dns", "network",
        "timeout", "tls", "headers", "service", "interrupted"
    };
    static const unsigned delays[] = {60, 300, 900, 3600};
    for (size_t i = 0; error && i < sizeof(transient)/sizeof(transient[0]); ++i) {
        if (!strcmp(error, transient[i])) {
            if (*failures < sizeof(delays)/sizeof(delays[0])) ++*failures;
            return delays[*failures - 1];
        }
    }
    *failures = 0;
    return 6 * 3600;
}

static const char hex[] = "0123456789abcdef";
void online_hex(char *out, const uint8_t *data, size_t n) {
    for (size_t i = 0; i < n; i++) {
        out[2*i] = hex[data[i] >> 4];
        out[2*i+1] = hex[data[i] & 15];
    }
    out[2*n] = 0;
}

static bool unhex(uint8_t *out, const char *s, size_t n) {
    if (n % 2) return false;
    for (size_t i = 0; i < n; i += 2) {
        const char *a = strchr(hex, s[i]), *b = strchr(hex, s[i+1]);
        if (!a || !b || !*a || !*b) return false;
        out[i/2] = (uint8_t)((a-hex)*16 + (b-hex));
    }
    return true;
}

static bool version_parts(const char *s, unsigned v[3]) {
    for (int i = 0; i < 3; ++i) {
        const char *start = s;
        v[i] = 0;
        while (*s >= '0' && *s <= '9') {
            if (s-start >= 9) return false;
            v[i] = v[i]*10 + (unsigned)(*s++ - '0');
        }
        if (s == start || (s-start > 1 && *start == '0') || *s++ != (i == 2 ? 0 : '.')) return false;
    }
    return true;
}

bool online_newer(const char *next, const char *current) {
    unsigned a[3], b[3];
    if (!version_parts(next, a) || !version_parts(current, b)) return false;
    for (int i = 0; i < 3; ++i)
        if (a[i] != b[i]) return a[i] > b[i];
    return false;
}

static bool app_header(const uint8_t *p, size_t n) {
    if (n < 89 || n > APP_PREFIX_MAX || n != 81u + p[80] || memcmp(p, "AQU1", 4) ||
        p[4] != 1 || (p[5] != 2 && p[5] != 3) || p[6] || p[7] || p[43] ||
        p[76] || p[77] || p[78] || p[79]) return false;
    unsigned v[3], tag = p[5] == 3 ? TARGET_BYTES : 0;
    uint32_t size;
    memcpy(&size, p+8, 4);
    return size >= 1024 && size <= 0x200000 && p[80] >= tag+8 && p[80] <= tag+72 &&
           version_parts((const char *)p+12, v);
}

const char *online_validate_app(const uint8_t *p, size_t n, const uint8_t *target) {
    if (!app_header(p, n)) return "header";
    size_t tag = p[5] == 3 ? TARGET_BYTES : 0;
    if (tag && (!target || memcmp(p+81, target, tag))) return "target";
    uint8_t signed_data[80+TARGET_BYTES];
    memcpy(signed_data, p, 80);
    memcpy(signed_data+80, p+81, tag);
    return ota_trusted(signed_data, 80+tag, p+81+tag, p[80]-tag) ? NULL : "signature";
}

static const char *field(cJSON *obj, const char *key) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(obj, key));
}

static const char *select_body(cJSON *root, const uint8_t *target, OnlineOffer *out) {
    const char *schema = field(root, "schema"), *layout = field(root, "layout");
    const char *project = field(root, "project"), *notes = field(root, "notes");
    cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "packages");
    if (!schema || strcmp(schema, "AQF1") || !layout || strcmp(layout, "pool-16mb-v2") ||
        !project || strcmp(project, "aquarium_tank")) return "layout";
    if (!notes || strlen(notes) >= sizeof(out->notes) || !cJSON_IsArray(list) ||
        !cJSON_GetArraySize(list) || cJSON_GetArraySize(list) > FEED_COUNT) return "manifest";
    uint8_t seen[FEED_COUNT][TARGET_BYTES];
    unsigned count = 0;
    bool generic = false, matched = false;
    cJSON *item;
    cJSON_ArrayForEach(item, list) {
        const char *s = cJSON_GetStringValue(item);
        size_t n = s ? strlen(s) : 0;
        uint8_t p[APP_PREFIX_MAX];
        if (!n || n > sizeof(p)*2 || !unhex(p, s, n) || !app_header(p, n/2)) return "manifest";
        if (p[5] == 3) {
            for (unsigned i = 0; i < count; ++i)
                if (!memcmp(seen[i], p+81, TARGET_BYTES)) return "manifest";
            memcpy(seen[count++], p+81, TARGET_BYTES);
            if (memcmp(p+81, target, TARGET_BYTES)) continue;
            matched = true;
        } else {
            if (generic) return "manifest";
            generic = true;
            if (matched) continue;
        }
        memcpy(out->prefix, p, n/2);
        out->prefix_len = n/2;
    }
    if (!out->prefix_len) return NULL; // targeted campaign for other devices
    const char *error = online_validate_app(out->prefix, out->prefix_len, target);
    if (error) return error;
    uint8_t digest[32];
    if (!ota_digest(out->prefix, out->prefix_len, digest)) return "digest";
    online_hex(out->file_id, digest, 8);
    memcpy(&out->bytes, out->prefix+8, 4);
    memcpy(out->version, out->prefix+12, 32);
    strcpy(out->notes, notes);
    return NULL;
}

const char *online_select(const char *json, size_t n, const uint8_t *target, OnlineOffer *out) {
    // Authenticate the exact bytes before parsing nested JSON. The outer
    // envelope is fixed, with optional trailing LF, never re-serialized.
    static const char start[] = "{\"signature\":\"";
    static const char middle[] = "\",\"manifest\":";
    *out = (OnlineOffer){0};
    if (!target || n > FEED_LIMIT || n < 46 || memchr(json, 0, n) ||
        memcmp(json, start, sizeof(start)-1)) return "manifest";
    if (json[n-1] == '\n') --n;
    const char *sig = json+sizeof(start)-1, *end = json+n-1;
    const char *sep = memchr(sig, '"', (size_t)(end-sig));
    uint8_t proof[72];
    if (*end != '}' || !sep || end-sep <= (ptrdiff_t)sizeof(middle) ||
        memcmp(sep, middle, sizeof(middle)-1) || sep-sig < 16 || sep-sig > 144 ||
        !unhex(proof, sig, (size_t)(sep-sig))) return "manifest";
    const char *body = sep+sizeof(middle)-1;
    if (!ota_trusted((const uint8_t *)body, (size_t)(end-body), proof, (size_t)(sep-sig)/2))
        return "signature";
    const char *parsed = NULL;
    cJSON *root = cJSON_ParseWithLengthOpts(body, (size_t)(end-body), &parsed, false);
    const char *err = root && parsed == end ? select_body(root, target, out) : "manifest";
    cJSON_Delete(root);
    return err;
}

bool online_redirect_allowed(const char *url) {
    static const char *hosts[] = {
        "https://release-assets.githubusercontent.com/",
        "https://objects.githubusercontent.com/",
        "https://github-releases.githubusercontent.com/"
    };
    if (!url || strpbrk(url, "\r\n\\ \t")) return false;
    for (size_t i = 0; i < sizeof(hosts)/sizeof(hosts[0]); ++i)
        if (!strncmp(url, hosts[i], strlen(hosts[i]))) return true;
    return false;
}

bool online_range_ok(const char *range, unsigned offset, unsigned total) {
    char expect[64];
    if (!offset || offset >= total || !range) return false;
    snprintf(expect, sizeof(expect), "bytes %u-%u/%u", offset, total-1, total);
    return !strcmp(range, expect);
}
