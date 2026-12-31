// Run the production partition manager and post-signature upload path against
// simulated NOR flash. Mock only the ESP-IDF adapters, NVS, HTTP and player.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <openssl/evp.h>

typedef struct { uint32_t address, size; } esp_partition_t;
typedef unsigned esp_partition_mmap_handle_t;
typedef void esp_netif_t;
typedef struct { const uint8_t *next; size_t left; } httpd_req_t;
#include "tank_assets.h"

enum { ESP_OK = 0, ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_MMAP_DATA = 2 };
#define ESP_LOGI(tag, ...) ((void)(tag))
#define ESP_LOGE ESP_LOGI
#define ESP_LOGW ESP_LOGI
#define vTaskDelay(t) ((void)(t))
static bool device_stopping(void) { return false; }
static bool device_battery_low(void) { return false; }

typedef EVP_MD_CTX *mbedtls_sha256_context;
#define mbedtls_sha256_init(ctx) (*(ctx) = EVP_MD_CTX_new())
#define mbedtls_sha256_free(ctx) EVP_MD_CTX_free(*(ctx))
#define mbedtls_sha256_starts(ctx, mode) (!EVP_DigestInit_ex(*(ctx), EVP_sha256(), NULL))
#define mbedtls_sha256_update(ctx, p, n) (!EVP_DigestUpdate(*(ctx), (p), (n)))
#define mbedtls_sha256_clone(dst, src) assert(EVP_MD_CTX_copy_ex(*(dst), *(src)))
#define mbedtls_sha256_finish(ctx, out) (!EVP_DigestFinal_ex(*(ctx), (out), NULL))
#define mbedtls_sha256(p, n, out, mode) (!EVP_Digest((p), (n), (out), NULL, EVP_sha256(), NULL))

static const esp_partition_t part = {ASSET_POOL_ADDRESS, ASSET_POOL_SIZE};
static uint8_t flash[ASSET_POOL_SIZE];
static int fault, operations;
static bool bad_format;
static const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *name) {
    assert(type == ESP_PARTITION_TYPE_DATA && subtype == 6 && !strcmp(name, "assets"));
    return &part;
}
static int esp_partition_mmap(const esp_partition_t *p, size_t at, size_t size, int mode,
                              const void **out, esp_partition_mmap_handle_t *handle) {
    assert(p == &part && !at && size == sizeof(flash) && mode == ESP_PARTITION_MMAP_DATA);
    *handle = 1;
    *out = flash;
    return ESP_OK;
}
static int esp_partition_erase_range(const esp_partition_t *p, size_t at, size_t size) {
    assert(p == &part && size == 4096 && !(at % 4096) && at <= sizeof(flash) - size);
    bool cut = ++operations == fault;
    memset(flash + at, 0xff, cut ? size / 2 : size);
    return cut;
}
static int esp_partition_write(const esp_partition_t *p, size_t at, const void *src, size_t size) {
    assert(p == &part && size <= 4096 && at <= sizeof(flash) - size);
    for (size_t i = 0; i < size; ++i) assert(flash[at+i] == 0xff);
    bool cut = ++operations == fault;
    memcpy(flash + at, src, cut ? size / 2 : size);
    return cut;
}
static int esp_partition_read(const esp_partition_t *p, size_t at, void *dst, size_t size) {
    assert(p == &part && size <= 4096 && at <= sizeof(flash) - size);
    memcpy(dst, flash + at, size);
    return ESP_OK;
}

#include "../../components/device/assets.c"
#include "../../components/device/asset_upload.c"

static OtaCheckpoint saved;
bool checkpoint_save(const OtaCheckpoint *cp) {
    saved = cp ? *cp : (OtaCheckpoint){0};
    return true;
}
bool checkpoint_read(OtaCheckpoint *cp) {
    *cp = saved;
    return saved.offset != 0;
}
bool ota_read_exact(httpd_req_t *req, uint8_t *buf, size_t size) {
    if (req->left < size) return false;
    memcpy(buf, req->next, size);
    req->next += size;
    req->left -= size;
    return true;
}
bool local_asset_validate(uint8_t role, const uint8_t *data, size_t size) {
    assert(size >= 16 && data[0] == role);
    return !bad_format;
}
void local_asset_prepare(uint8_t role) { tank_asset_unmap(role); }
bool local_asset_reload(uint8_t role) {
    bool ok = tank_asset_mount(role, NULL, NULL, NULL);
    tank_asset_set_parsed(role, ok);
    return ok;
}

enum { OLD = 17001, NEW = 70019, SMALL = 9001 };
static uint8_t data[ASSET_CAPACITY];
static const char *upload(uint8_t role, unsigned size, unsigned offset, unsigned available) {
    uint8_t head[80] = {0};
    assert(offset < size && size <= sizeof(data));
    memset(data, size % 251, size);
    data[0] = role;
    memcpy(head+12, "test", 4);
    assert(!mbedtls_sha256(data, size, head+44, 0));
    httpd_req_t stream = {data+offset, available};
    return local_install_asset(&stream, head, role, size, offset);
}
static void check(uint8_t role, size_t size) {
    const uint8_t *ptr;
    size_t n;
    assert(tank_asset_mount(role, &ptr, &n, NULL) && n == size && ptr[0] == role);
    for (size_t i = 1; i < n; ++i) assert(ptr[i] == size % 251);
    tank_asset_set_parsed(role, true);
}
static void reset_flash(uint8_t role, size_t peer) {
    memset(flash, 0xff, sizeof(flash));
    fault = 0;
    checkpoint_save(NULL);
    assert(tank_assets_init());
    assert(!upload(7-role, peer, 0, peer));
    assert(!upload(role, OLD, 0, OLD));
    operations = 0;
}

static void test_power_cut(uint8_t role) {
    reset_flash(role, SMALL);
    assert(!upload(role, NEW, 0, NEW));
    int count = operations;
    // Tear each erase/write in turn, including the journal, destination,
    // new header and final journal erase. Only complete images may mount.
    for (int n = 1; n <= count; ++n) {
        reset_flash(role, SMALL);
        fault = n;
        assert(upload(role, NEW, 0, NEW));
        fault = 0;
        assert(tank_assets_init());
        check(7-role, SMALL);
        check(role, n <= 2 * (int)(asset_span(NEW) / ASSET_SECTOR) + 2 ? OLD : NEW);
        assert(tank_assets_init());
        check(7-role, SMALL);
    }
}

static void test_resume(uint8_t role, size_t peer, bool staged) {
    reset_flash(role, peer);
    AssetPlan plan;
    assert(tank_asset_plan(role, NEW, &plan) && (plan.write != plan.data) == staged);
    assert(!strcmp(upload(role, NEW, 0, 0), "interrupted"));
    assert(!operations);
    check(role, OLD);
    assert(!strcmp(upload(role, NEW, 0, 42000), "interrupted"));
    assert(saved.offset == 32768 && saved.role == role && saved.slot == part.address + plan.write);
    assert(tank_assets_init());
    if (staged) check(role, OLD);
    else assert(!tank_asset_mount(role, NULL, NULL, NULL));
    check(7-role, peer);
    assert(!strcmp(upload(role, NEW, 4096, NEW), "offset"));
    assert(!strcmp(upload(role, NEW-1, saved.offset, NEW), "offset"));
    assert(!upload(role, NEW, saved.offset, NEW-saved.offset));
    assert(!saved.offset);
    check(role, NEW);
    check(7-role, peer);
}

int main(void) {
    for (uint8_t role = 3; role <= 4; ++role) {
        test_power_cut(role);
        test_resume(role, SMALL, true);
        test_resume(role, ASSET_CAPACITY - asset_span(NEW), false);
        reset_flash(role, SMALL);
        bad_format = true;
        assert(!strcmp(upload(role, NEW, 0, NEW), "image"));
        bad_format = false;
        check(role, OLD);
        assert(!strcmp(upload(role, NEW, 0, 44000), "interrupted"));
        flash[saved.slot - part.address + 1024] ^= 1;
        assert(!strcmp(upload(role, NEW, saved.offset, NEW), "prefix"));
        assert(!saved.offset);
        check(role, OLD);
        assert(!strcmp(upload(role, ASSET_CAPACITY, 0, 0), "capacity"));
        check(role, OLD);
        check(7-role, SMALL);
    }
    puts("PASS simulated flash: torn erase/write, journal replay, in-place and staged resume, prefix and peer checks");
}
