#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
out="${BUILD_DIR:-build}/display"
mkdir -p "$out"
for mode in DIRECT BRIDGE; do
    gcc -std=c11 -O2 -Wall -Werror -Wno-unused-function -I firmware -DMAPLE_$mode tests/test_display.c -o "$out/test"
    "$out/test" "$out"
done
