#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to a Pico SDK checkout with submodules}"
case "${1:-bridge}" in
    bridge) mode=OFF; target=bridge; name=maple_net-template ;;
    direct) mode=ON; target=direct; name=QuakeIII-Direct-template ;;
    *) echo 'Usage: bash firmware/build.sh [bridge|direct]' >&2; exit 2 ;;
esac
dir="${BUILD_DIR:-build}/$target"
args=()
if [ -n "${PICOTOOL_FETCH_FROM_GIT_PATH:-}" ]; then
    args+=("-DPICOTOOL_FETCH_FROM_GIT_PATH=$PICOTOOL_FETCH_FROM_GIT_PATH")
fi
cmake -S firmware -B "$dir" "-DMAPLE_DIRECT=$mode" -DCMAKE_BUILD_TYPE=Release "${args[@]}"
cmake --build "$dir" --parallel "${JOBS:-4}"
mkdir -p dist
cp "$dir/maple_net.uf2" "dist/$name.uf2"
