#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to a Pico SDK checkout with submodules}"
lw="$PICO_SDK_PATH/lib/lwip"
src="$lw/src"
out="${BUILD_DIR:-build}/direct-host"
mkdir -p "$out"
ulimit -c 0
flags=(-g -O1)
if [[ "${SANITIZE:-0}" == 1 ]]; then
  flags+=(-fsanitize=address,undefined -fno-sanitize-recover=all)
fi
gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_direct.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
  -o "$out/test"
"$out/test" "$@"
