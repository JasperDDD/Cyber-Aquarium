// Exercise freestanding AQA1 asset partition header builder & validator under ASan/UBSan.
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
    assert(asset_header_valid(&h, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_BGM, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_REEF, 2970646u, hdr_sha));
    assert(!asset_header_valid(&h, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, payload_sha));

    // Verify tamper rejections across every header field
    AssetHeader bad = h;
    bad.magic[3] = '2';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.flags = 1;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.reserved = 1;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.size = 15;
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.version[0] = '\0';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.version[31] = 'x';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    bad = h; bad.version[2] = '\n';
    assert(!asset_header_valid(&bad, ASSET_ROLE_REEF, 0x600000u - ASSET_PAYLOAD_OFFSET, hdr_sha));

    // BGM header valid
    asset_header_fill(&h, ASSET_ROLE_BGM, 3222504u, ver, payload_sha, hdr_sha);
    assert(asset_header_valid(&h, ASSET_ROLE_BGM, 0x5F0000u - ASSET_PAYLOAD_OFFSET, hdr_sha));
    puts("PASS AQA1 split asset partition header validation (reef/bgm, bounds, tamper rejection)");
    return 0;
}
