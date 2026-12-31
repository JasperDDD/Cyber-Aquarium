// Feed interoperability: the actual ESP policy reads packages made by ota.py.
// Use OpenSSL on the host in place of the ESP-IDF mbedTLS adapter.
#include "online_feed.h"
#include <assert.h>
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <stdio.h>
#include <string.h>

static EVP_PKEY *key;
bool ota_trusted(const uint8_t *data, size_t n, const uint8_t *sig, size_t len) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    assert(ctx && EVP_DigestVerifyInit(ctx, NULL, EVP_sha256(), NULL, key) == 1);
    bool ok = EVP_DigestVerify(ctx, sig, len, data, n) == 1;
    EVP_MD_CTX_free(ctx);
    return ok;
}
bool ota_digest(const void *data, size_t n, uint8_t hash[32]) {
    return EVP_Digest(data, n, hash, NULL, EVP_sha256(), NULL) == 1;
}

int main(int argc, char **argv) {
    assert(argc == 4);
    FILE *fp = fopen(argv[1], "rb");
    assert(fp);
    key = d2i_PUBKEY_fp(fp, NULL);
    assert(key);
    fclose(fp);
    fp = fopen(argv[2], "rb");
    assert(fp);
    char buf[FEED_LIMIT+1];
    size_t n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    assert(n > 0 && n <= FEED_LIMIT);
    unsigned failures = 0;
    assert(online_recheck_seconds("clock", &failures) == 60);
    assert(online_recheck_seconds("network", &failures) == 300);
    assert(online_recheck_seconds("timeout", &failures) == 900);
    for (int i = 0; i < 200; ++i)
        assert(online_recheck_seconds("dns", &failures) == 3600 && failures == 4);
    assert(online_recheck_seconds(NULL, &failures) == 21600 && failures == 0);
    assert(online_recheck_seconds("headers", &failures) == 60);
    assert(online_recheck_seconds("signature", &failures) == 21600 && failures == 0);
    assert(online_recheck_seconds("certificate", &failures) == 21600);
    assert(online_recheck_seconds("unpublished", &failures) == 21600);
    assert(online_recheck_seconds("interrupted", &failures) == 60);
    assert(online_newer("1.10.0", "1.9.99"));
    assert(!online_newer("1.2.3", "1.2.3"));
    assert(!online_newer("2.00.0", "1.2.3"));
    assert(!online_newer("9999999999.1.0", "1.2.3"));
    assert(online_redirect_allowed("https://release-assets.githubusercontent.com/git/release?token=test"));
    assert(!online_redirect_allowed("http://release-assets.githubusercontent.com/git/release"));
    assert(!online_redirect_allowed("https://objects.githubusercontent.com.example.org/other"));
    assert(!online_redirect_allowed("https://objects.githubusercontent.com@elsewhere.test/other"));
    assert(online_range_ok("bytes 32937-99999/100000", 32937, 100000));
    assert(!online_range_ok("bytes 32768-99999/100000", 32937, 100000));
    assert(!online_range_ok("bytes 32937-99999/100001", 32937, 100000));
    uint8_t raw[16] = {0}, target[32], other[32];
    assert(ota_digest(raw, sizeof(raw), target));
    raw[0] = 42;
    assert(ota_digest(raw, sizeof(raw), other));
    OnlineOffer offer;
    const char *err = online_select(buf, n, target, &offer);
    if (!strcmp(argv[3], "reject")) {
        assert(err);
    } else {
        assert(!err && offer.prefix_len && offer.prefix[5] == 3 && offer.bytes == 131072);
        assert(!strcmp(offer.version, "2.0.0") && !strcmp(offer.notes, "测试升级"));
        assert(!strncmp(argv[3], offer.file_id, 16));
        assert(!online_validate_app(offer.prefix, offer.prefix_len, target));
        assert(!strcmp(online_validate_app(offer.prefix, offer.prefix_len, other), "target"));
        memcpy(offer.prefix+81, other, TARGET_BYTES);
        assert(!strcmp(online_validate_app(offer.prefix, offer.prefix_len, other), "signature"));
        assert(!online_select(buf, n, other, &offer));
        if (strstr(argv[3], "only")) assert(!offer.prefix_len);
        else assert(offer.prefix_len && offer.prefix[5] == 2 && !strcmp(offer.version, "2.1.0"));
        buf[20] = buf[20] == 'a' ? 'b' : 'a';
        assert(online_select(buf, n, target, &offer));
        for (size_t i = 0; i < n; ++i) assert(online_select(buf, i, target, &offer));
    }
    EVP_PKEY_free(key);
    puts("PASS C feed policy, bounded retry, signature, targeting, version, HTTPS redirect and Range");
    return 0;
}
