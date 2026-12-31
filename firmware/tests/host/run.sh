#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

export PYTHONDONTWRITEBYTECODE=1
export UBSAN_OPTIONS="halt_on_error=1"
echo "Generating temporary demo assets in $tmp ..."
python3 ../tools/make_demo_assets.py --out-dir "$tmp"
REEF_ASSET="$tmp/reef.rle"
BGM_ASSET="$tmp/bgm.qoa"

gcc -std=c11 -Wall -Wextra -Werror -fsanitize=undefined,address -fno-omit-frame-pointer -no-pie -O1 \
 -Icomponents/aquarium/include -Icomponents/graphics/include components/aquarium/world.c \
 components/graphics/graphics.c tests/host/behavior.c -lm -o "$tmp/behavior"
"$tmp/behavior"

gcc -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie -Icomponents/aquarium_power components/aquarium_power/test/key_test.c -o "$tmp/key"
"$tmp/key"

gcc -std=c11 -Wall -Wextra -Werror -O2 -fsanitize=address,undefined -no-pie \
 -DAQUARIUM_LOCAL_OTA=1 tests/host/duo_test.c apps/tank/main/duo/reef.c apps/tank/main/reef_scan.c -o "$tmp/duo"
"$tmp/duo" "$REEF_ASSET"

gcc -std=c11 -Wall -Wextra -Werror -O2 -fsanitize=address,undefined -no-pie \
 tests/host/bgm_test.c apps/tank/main/duo/bgm_qoa.c -lm -o "$tmp/bgm"
"$tmp/bgm" "$BGM_ASSET"

gcc -std=c11 -Wall -Wextra -Werror -O2 -fsanitize=address,undefined -no-pie \
 tests/host/assets_test.c -o "$tmp/assets"
"$tmp/assets"

# Provide the ESP-IDF include names for the in-memory flash adapter.
mkdir -p "$tmp/include/mbedtls" "$tmp/include/freertos"
for header in esp_partition.h esp_log.h mbedtls/sha256.h freertos/FreeRTOS.h freertos/task.h \
              esp_http_server.h esp_netif.h device.h; do
    touch "$tmp/include/$header"
done
gcc -std=c11 -Wall -Wextra -Werror -O2 -fsanitize=address,undefined -no-pie \
 -DESP_PLATFORM -I"$tmp/include" -Icomponents/device/include tests/host/asset_flash_test.c \
 -lcrypto -o "$tmp/flash"
"$tmp/flash"

gcc -std=c11 -Wall -Wextra -Werror -O2 -fsanitize=address,undefined -no-pie \
 -Icomponents/device components/device/online_feed.c tests/host/online_test.c \
 $(pkg-config --cflags --libs libcjson) -lcrypto -o "$tmp/online"
export AQ_ONLINE_TEST="$tmp/online"

python3 -m unittest tests/host/local_ota.py -v
