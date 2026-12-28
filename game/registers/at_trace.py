"""Decode the last AFO AT trace in a Maple2WiFi debug_server.py log."""
import argparse
from itertools import groupby
from pathlib import Path
import re

BLOCK = re.compile(r"AT6 offset=(\d+) total=(\d+) stop=([0-3]) data=([0-9a-f]{2,128})$")
STATES = ["open", "CONNECT", "capture full", "non-AT byte"]


def decode(lines):
    data, stop, tick = [], 0, None
    for line in lines:
        sample = re.search(r"AFO4 stage=\S+ tick=(\d+)", line)
        if sample:
            current = int(sample[1])
            if tick is not None and tick > current + 128 and tick < 65000:
                data, stop = [], 0
            tick = current
        match = BLOCK.search(line.strip())
        if not match:
            continue
        offset, total, status = map(int, match.groups()[:3])
        if not 0 <= offset < total <= 256 or offset % 64:
            continue
        if len(match[4]) != 2 * min(total - offset, 64):
            continue
        raw = bytes.fromhex(match[4])
        if any(data[i] not in (None, value) for i, value in enumerate(raw, offset) if i < len(data)):
            data, stop = [], 0
        data.extend([None] * (total - len(data)))
        data[offset:offset + len(raw)] = raw
        stop = max(status, stop)
    return data, stop


def transcript(data):
    # Group consecutive callbacks in one direction. Preserve all terminators.
    for direction, group in groupby(data, lambda v: None if v is None else v >> 7):
        if direction is None:
            yield f"[missing {len(list(group))} bytes]"
        else:
            payload = bytes(v & 127 for v in group).decode("ascii")
            yield f"{'Modem' if direction else 'Game ':5}  {payload!r}"


def compare(data, reference):
    for high, label in [(0, "Game"), (1, "Modem")]:
        def stream(src):
            return bytes(v & 127 for v in src if v >> 7 == high)
        a, b = stream(data), stream(reference)
        if a == b:
            yield f"{label} matches Flycast ({len(a)} bytes)"
        else:
            i = next((n for n, pair in enumerate(zip(a, b)) if pair[0] != pair[1]), min(len(a), len(b)))
            yield f"{label} first difference at byte {i} (zero-based)"
            yield f"  Hardware  {a[i:i+48]!r}"
            yield f"  Flycast  {b[i:i+48]!r}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--reference", type=Path, default=Path(__file__).with_name("flycast.bin"))
    args = parser.parse_args()
    with args.log.open(encoding="utf-8", errors="replace") as f:
        data, stop = decode(f)
    if not data:
        raise SystemExit("No AT6 samples yet for this boot.")
    print(f"Hardware trace ({len(data)} bytes, {STATES[stop]})")
    print(*transcript(data), sep="\n")
    if None in data:
        raise SystemExit("Incomplete capture. Wait for repeated blocks and run again.")
    if args.reference.exists():
        print(*compare(data, args.reference.read_bytes()), sep="\n")


if __name__ == "__main__":
    main()
