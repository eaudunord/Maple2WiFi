"""Summarize serial link pressure from a Maple2WiFi debug log."""
import argparse
from pathlib import Path
import re

HEADER = re.compile(r"M2W1 seq=(\d+) ms=\d+ session=(\d+) ")
FIELD = re.compile(r"\bserial=(\d+)/(\d+)/(\d+)/(\d+)/(\d+)/(\d+)(?:\s|$)")
POLL = re.compile(r"\bpoll=(\d+)/(\d+)/(\d+)(?:\s|$)")
LIMIT = re.compile(r"\brx_limit=(192|224)\b")


def summaries(lines):
    """Keep consecutive reports together. Never combine across a sequence gap."""
    session = previous = None
    polls = tx = rx = split = limited = peak = intervals = elapsed = longest = 0
    first = last = ""
    limit = 192
    for line in lines:
        header = HEADER.search(line)
        if header:
            seq, token = map(int, header.groups())
            if token != session or seq != previous + 1:
                if polls:
                    yield first, last, session, polls, tx, rx, split, limited, peak, intervals, elapsed, longest, limit
                polls = tx = rx = split = limited = peak = intervals = elapsed = longest = 0
            previous, session = seq, token
        if not session or " LATENCY_US " not in line:
            continue
        serial, poll = FIELD.search(line), POLL.search(line)
        if not serial or not poll:
            continue
        n, t, r, s, l, p = map(int, serial.groups())
        if not n or t > n or r > n or s > r or r + l > n:
            continue
        width = LIMIT.search(line)
        limit = int(width[1]) if width else 192
        stamp = re.match(r"\d{4}-\d\d-\d\dT(\d\d:\d\d:\d\d)", line)
        last = stamp[1] if stamp else "?"
        if not polls:
            first = last
        polls += n
        tx += t
        rx += r
        split += s
        limited += l
        peak = max(peak, p)
        count, mean, high = map(int, poll.groups())
        intervals += count
        elapsed += count * mean
        longest = max(longest, high)
    if polls:
        yield first, last, session, polls, tx, rx, split, limited, peak, intervals, elapsed, longest, limit


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("log", type=Path)
    args = ap.parse_args()
    found = False
    with args.log.open(encoding="utf-8", errors="replace") as lines:
        for start, end, session, n, tx, rx, split, limited, peak, count, total, high, limit in summaries(lines):
            found = True
            mean = f"{total/count/1000:.2f}" if count else "unknown"
            print(f"{start}-{end}  session {session}  RX {limit}  {n} polls  interval mean/max {mean}/{high/1000:.2f} ms")
            print(f"  Full uploads {tx}, full replies {rx}, splits {split} ({split/n:.1%}), "
                  f"credit limited {limited} ({limited/n:.1%}), peak remaining {peak} bytes")
    if not found:
        print("No serial counters found. Use a modem session with timing diagnostics enabled on updated firmware.")


if __name__ == "__main__":
    main()
