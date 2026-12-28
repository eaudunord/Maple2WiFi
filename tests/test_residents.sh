#!/usr/bin/env bash
set -euo pipefail
build=$(realpath "${1:?loader build directory}")
pair=$(realpath "${2:?paired directory}")
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
gcc -O2 -I"$build" -Ifirmware -Igame/shared tests/test_residents.c -lcrypto -lz -o "$work/check"
export PYTHONPATH="$PWD"
cd "$work"
ulimit -c 0
python3 -B - "$pair" <<'PY' | ./check
import sys, struct, hmac
from pathlib import Path
from patch_service import Service
s = Service(Path(sys.argv[1]))
nonce = b"12345678"
sys.stdout.buffer.write(s.key + nonce)
for i in range(2):
    data = bytearray(s.full)
    struct.pack_into("<I", data, 8, s.revision + i)
    sys.stdout.buffer.write(data + hmac.digest(s.key, nonce + data, "sha256"))
PY
