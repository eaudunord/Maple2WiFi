#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
repo="$PWD"
sdk="${PICO_SDK_PATH:?Set PICO_SDK_PATH}"
d=$(mktemp -d)
trap 'rm -rf -- "$d"' EXIT
cd "$d"
cp "$repo/firmware/vpn_tls.h" .
export CFLAGS="-I$d -DMBEDTLS_CONFIG_FILE=\\\"vpn_tls.h\\\""
cmake -S "$sdk/lib/mbedtls" -B tls -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DMBEDTLS_FATAL_WARNINGS=OFF >/dev/null
cmake --build tls --target mbedcrypto -j6 >/dev/null
gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
    "$repo/tests/test_ota.c" -Ltls/library -lmbedcrypto -o device
PYTHONPATH="$repo" python3 -B "$repo/tests/test_ota.py" ./device "$@"

# Exercise SD mode with its own OTA authorization context and simulated vault.
gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' -DM2W_SD_CONFIG \
    "$repo/tests/test_ota.c" -Ltls/library -lmbedcrypto -o sd_device
M2W_SD_CONFIG=1 PYTHONPATH="$repo" python3 -B "$repo/tests/test_ota.py" ./sd_device
gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
    "$repo/tests/test_sd_settings.c" -Ltls/library -lmbedcrypto -o sd_settings
./sd_settings

gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' -DM2W_SD_CONFIG -DM2W_DUAL_BOOT \
    "$repo/tests/test_ota.c" -Ltls/library -lmbedcrypto -o dual_device
M2W_DUAL_BOOT=1 M2W_SD_CONFIG=1 PYTHONPATH="$repo" python3 -B "$repo/tests/test_ota.py" ./dual_device
gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' -DM2W_SD_CONFIG -DM2W_DUAL_BOOT -DM2W_FEEDS \
    "$repo/tests/test_ota.c" -Ltls/library -lmbedcrypto -o preview_device
M2W_DUAL_BOOT=1 M2W_SD_CONFIG=1 PYTHONPATH="$repo" python3 -B "$repo/tests/test_ota.py" ./preview_device
if [[ -n "${M2W_LOADER:-}" ]]; then
    gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"'         "$repo/tests/test_loader.c" -Ltls/library -lmbedcrypto -o test_loader
    ./test_loader "$M2W_LOADER"
fi
if [[ -f "$repo/index.json" && -d "$repo/patches/packages" ]]; then
    printf '%s\n' 'static const unsigned part_sizes[3]={0}; static const unsigned char builtin_cat[1536]={0};' >catalog.h
    gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
        "$repo/tests/test_catalog_feed.c" -Ltls/library -lmbedcrypto -o catalog
    python3 -B "$repo/tests/catalog_feed.py" "${M2W_CATALOG_KIT:-}" | ./catalog
fi
if [[ -n "${M2W_POLICY_SITE:-}" ]]; then
    gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
        "$repo/tests/test_release_policy.c" -Ltls/library -lmbedcrypto -o policy
    (cd "$M2W_POLICY_SITE" && "$d/policy")
fi
if [[ -n "${M2W_PAIR_SITE:-}" ]]; then
    # Build against the throwaway fixture public key in isolation.
    mkdir pair
    cp "$repo"/firmware/*.h pair/
    cp "$M2W_PAIR_SITE/feed_key.h" pair/
    gcc -O2 -Ipair -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
        "$repo/tests/test_pair.c" -Ltls/library -lmbedcrypto -o test_pair
    (cd "$M2W_PAIR_SITE" && "$d/test_pair")
fi
if [[ -n "${M2W_FEED_SITE:-}" ]]; then
    gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
        "$repo/tests/test_device_feed.c" -Ltls/library -lmbedcrypto -o test_device_feed
    read -r magic gen fw rollback size app patch undo bytes disc digest < "$M2W_FEED_SITE/device.txt"
    if [[ "$magic" == M2W2 || "$magic" == M2W3 ]]; then
        ./test_device_feed "$M2W_FEED_SITE/device.txt" "$M2W_FEED_SITE/firmware/$app.bin"
    else
        ./test_device_feed "$M2W_FEED_SITE/device.txt" "$M2W_FEED_SITE/packages/$digest.m2w" "$M2W_FEED_SITE/firmware/$app.bin"
    fi
fi

for test in test_dcnow test_dc_profile test_repository test_setup_session; do
    gcc -O2 -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
        "$repo/tests/$test.c" -Ltls/library -lmbedcrypto -o "$test"
    if [ "$test" = test_repository ]; then
        PYTHONPATH="$repo" python3 -B "$repo/tests/test_repository.py" | ./test_repository
    else
        "./$test"
    fi
done

# Drive the real modem and Ethernet handlers with a simulated DCNow socket.
lw="$sdk/lib/lwip"
src="$lw/src"
gcc -O1 -Wl,--wrap=auth_check_passwd,--wrap=sifvjcomp,--wrap=vj_compress_tcp,--wrap=vj_uncompress_uncomp,--wrap=vj_uncompress_tcp \
    -fno-strict-aliasing -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -DM2W_BBA \
    -I. -I"$repo/firmware" -I"$sdk/lib/mbedtls/include" '-DMBEDTLS_CONFIG_FILE="vpn_tls.h"' \
    -I"$src/include" -I"$lw/contrib/ports/unix/port/include" "$repo/tests/test_dc_gate.c" \
    "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
    -Ltls/library -lmbedcrypto -o test_dc_gate
./test_dc_gate
