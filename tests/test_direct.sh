#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to a Pico SDK checkout with submodules}"
lw="$PICO_SDK_PATH/lib/lwip"
src="$lw/src"
out="${BUILD_DIR:-build}/direct-host"
mkdir -p "$out"
ulimit -c 0
flags=(-g -O1 -fno-strict-aliasing -Wl,--wrap=auth_check_passwd,--wrap=sifvjcomp,--wrap=vj_compress_tcp,--wrap=vj_uncompress_uncomp,--wrap=vj_uncompress_tcp)
if [[ "${SANITIZE:-0}" == 1 ]]; then
  flags+=(-fsanitize=address,undefined -fno-sanitize-recover=all)
fi
gcc "${flags[@]}" -I firmware tests/test_bulk.c -o "$out/bulk"
"$out/bulk"
gcc "${flags[@]}" -I firmware tests/test_native.c -o "$out/native"
"$out/native"
gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -DTEST_VJ -Wl,--wrap=ip4_input -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_direct.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
  -o "$out/test"
M2W_PAP_CASE=1 "$out/test"
"$out/test" "$@"
M2W_COMBINED_HANGUP=1 "$out/test" "$@"
gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -DM2W_BBA -DLWIP_NETIF_LOOPBACK=1 -DLWIP_HAVE_LOOPIF=1 \
  -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_tunnel.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
  -o "$out/tunnel"
"$out/tunnel"
gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -DM2W_BBA -DM2W_TIMING '-DTIMING_US=(sys_now()*1000u)' \
  -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_bba.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
  -o "$out/bba"
"$out/bba"

gcc "${flags[@]}" -DSYS_LIGHTWEIGHT_PROT=0 -DMAPLE_DIRECT -DM2W_BBA -DM2W_SPLIT -DM2W_DCLOAD -DM2W_TIMING '-DTIMING_US=(sys_now()*1000u)' \
  -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_split.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c "$src"/netif/ppp/*.c \
  -o "$out/split"
"$out/split" --dcload
"$out/split"

# Exercise the router mapping with a game address different from the
# management client that initiates the UPnP request.
gcc -O1 -DM2W_SPLIT -DSYS_LIGHTWEIGHT_PROT=0 -DLWIP_NETIF_LOOPBACK=1 -DLWIP_HAVE_LOOPIF=1 \
  -I firmware -I "$src/include" -I "$lw/contrib/ports/unix/port/include" \
  tests/test_network.c "$src"/core/*.c "$src"/core/ipv4/*.c "$src"/netif/ethernet.c \
  -o "$out/split_ig"
"$out/split_ig"
