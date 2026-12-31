#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to a Pico SDK checkout with submodules}"
dir="${BUILD_DIR:-build}/maple2wifi"
if [ -n "${M2W_VERSION:-}" ]; then
    M2W_RELEASE=$(python3 release_policy.py --version "$M2W_VERSION")
    M2W_MIN_LOADER=${M2W_MIN_LOADER:-1}
fi
args=("-DM2W_MIN_LOADER=${M2W_MIN_LOADER:-0}" "-DM2W_RELEASE=${M2W_RELEASE:-}")
args+=("-DM2W_PROFILE_HEADER=${M2W_PROFILE_HEADER:-}")
if [ -n "${PICOTOOL_FETCH_FROM_GIT_PATH:-}" ]; then
    args+=("-DPICOTOOL_FETCH_FROM_GIT_PATH=$PICOTOOL_FETCH_FROM_GIT_PATH")
fi
cmake -S firmware -B "$dir" -DCMAKE_BUILD_TYPE=MinSizeRel "${args[@]}"
cmake --build "$dir" --parallel "${JOBS:-6}"
mkdir -p dist
python3 dual_boot.py "$dir/maple_net.uf2" dist/Maple2WiFi.uf2
