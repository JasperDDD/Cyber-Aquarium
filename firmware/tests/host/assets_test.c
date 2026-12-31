// Exercise freestanding AQA2 asset partition header builder & validator under ASan/UBSan.
#include "../../components/device/include/tank_assets.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    AssetHeader h;
    uint8_t payload_sha[32], hdr_sha[32];
    for (unsigned i = 0; i < 32; ++i) {
        payload_sha[i] = (uint8_t)(i * 7u + 3u);
        hdr_sha[i] = (uint8_t)(0xA5u ^ (i * 11u));
    }
    char ver[32] = {0};
    strcpy(ver, "1.4.0");
    asset_header_fill(&h, ASSET_ROLE_REEF, 2970647u, ver, payload_sha, hdr_sha);
    assert(asset_header_valid(&h, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_BGM, ASSET_CAPACITY, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_REEF, 2970646u, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_REEF, ASSET_CAPACITY, payload_sha));

    // Verify tamper rejections across every header field
    AssetHeader bad = h;
    bad.magic[3] = '1';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.flags = 1;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.reserved = 1;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.size = 15;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.version[0] = '\0';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.version[31] = 'x';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));
    bad = h; bad.version[2] = '\n';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, ASSET_CAPACITY, hdr_sha));

    // BGM header valid
    asset_header_fill(&h, ASSET_ROLE_BGM, 3222504u, ver, payload_sha, hdr_sha);
    assert(asset_header_valid(&h, ASSET_ROLE_BGM, ASSET_CAPACITY, hdr_sha));
    AssetPlan a;
    const uint32_t mib = 1024u * 1024u;
    assert(ASSET_POOL_ADDRESS + ASSET_POOL_SIZE == 16u * mib);
    assert(ASSET_CAPACITY == 12505088u);
    assert(!asset_plan(&a, ASSET_ROLE_APP, 200, 0, 0));
    assert(!asset_plan(&a, ASSET_ROLE_REEF, UINT32_MAX, 0, 0));
    assert(!asset_plan(&a, ASSET_ROLE_BGM, ASSET_CAPACITY, 0, 1));
    assert(!asset_plan(&a, ASSET_ROLE_REEF, 200, ASSET_CAPACITY, 1));
    assert(asset_plan(&a, ASSET_ROLE_REEF, 10*mib, 0, mib) && a.data == ASSET_DATA);
    assert(asset_plan(&a, ASSET_ROLE_BGM, 8*mib-1, 1, 3*mib) && a.data == ASSET_POOL_SIZE-8*mib);
    for (uint8_t role = 3; role <= 4; ++role) {
        for (uint32_t peer = 0; peer < ASSET_CAPACITY; peer += 17331) {
            uint32_t cap = ASSET_CAPACITY - asset_span(peer);
            if (!cap) continue;
            assert(!asset_plan(&a, role, cap+1, 0, peer));
            assert(asset_plan(&a, role, cap, 0, peer) && a.span == cap && a.data == a.write);
            for (uint32_t own = 1; own <= cap; own += 312719) {
                uint32_t limit = asset_stage_limit(cap, asset_span(own));
                if (limit) {
                    assert(asset_plan(&a, role, limit, own, peer));
                    assert(a.data != a.write);
                    if (role == ASSET_ROLE_REEF) {
                        assert(a.write >= ASSET_DATA + asset_span(own) && a.write >= a.data + a.span);
                        assert(a.write + a.span == ASSET_POOL_SIZE - asset_span(peer));
                    } else {
                        assert(a.write + a.span <= ASSET_POOL_SIZE - asset_span(own) && a.write + a.span <= a.data);
                        assert(a.write == ASSET_DATA + asset_span(peer));
                    }
                }
                assert(asset_plan(&a, role, limit+16, own, peer) && a.data == a.write);
            }
        }
    }
    puts("PASS AQA2 shared pool headers, alignment, capacity, staging and non-overlap");
    return 0;
}
