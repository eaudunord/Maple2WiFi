#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to a Pico SDK checkout with submodules}"
lw="$PICO_SDK_PATH/lib/lwip"
src="$lw/src"
out="${BUILD_DIR:-build}/tcp-host"
mkdir -p "$out"
ulimit -c 0
flags=(-g -O1)
if [[ "${SANITIZE:-0}" == 1 ]]; then
  flags+=(-fsanitize=address,undefined -fno-sanitize-recover=all)
fi
gcc "${flags[@]}" tests/test_ce.c -o "$out/ce"
"$out/ce"
for test in tcp network; do
gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DLWIP_NETIF_LOOPBACK=1 -DLWIP_HAVE_LOOPIF=1 \
  -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  "tests/test_$test.c" "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c -o "$out/test"
"$out/test"
done
