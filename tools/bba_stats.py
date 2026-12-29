"""Compare Maple broadband timings for one game run per log or time range."""
import argparse
from collections import Counter
from pathlib import Path
import re


def summarize(lines, start="", until=""):
    counts, totals, samples, peaks = (Counter() for _ in range(4))
    bad = 0
    for line in lines:
        if "_US " not in line:
            continue
        if (start and line < start) or (until and line >= until):
            continue
        match = re.search(r"\b(UT_DC_US|SERVICE_US|LATENCY_US) (.*)", line)
        if not match:
            continue
        kind, fields = match.groups()
        raw = dict(re.findall(r"(\w+)=(\S+)", fields))
        try:
            row = {key: tuple(int(n) for n in text.split("/")) for key, text in raw.items()}
            if any(n < 0 for values in row.values() for n in values):
                raise ValueError
            if kind == "UT_DC_US":
                tx, queued, polls, fit, rejects, depth = (
                    row[k][0] for k in ("tx_polls", "queued_polls", "polls", "fit", "rejects", "depth_max"))
                paired, = row.get("paired", (0,))
                triple, quad, partial = row.get("batch", (0, 0, 0))
                if not (triple + quad <= paired <= tx <= polls and
                        partial <= paired and fit <= queued <= polls):
                    raise ValueError
                for k in ("submit", "busy", "rx"):
                    if len(row[k]) != 3:
                        raise ValueError
                counts.update(dict(tx=tx, queued=queued, polls=polls, fit=fit, rejects=rejects,
                                   paired=paired, triple=triple, quad=quad, partial=partial,
                                   measured=tx if "paired" in row else 0))
                peaks["depth"] = max(peaks["depth"], depth)
            elif kind == "SERVICE_US":
                counts["slow"] += row["slow"][0]
                for k in ("net", "dc_net", "vpn", "game", "dc", "aux", "log", "panel"):
                    if k in row:
                        peaks[k] = max(peaks[k], row[k][0])
                continue
            elif "serial" in row:
                continue
            for k in ("submit", "busy", "rx", "poll", "udp_out", "udp_in"):
                if k in row and len(row[k]) == 3:
                    n, avg, high = row[k]
                    samples[k] += n
                    totals[k] += n * avg
                    peaks[k] = max(peaks[k], high)
        except (KeyError, ValueError):
            bad += 1
    if counts["polls"]:
        yield ("polls={polls} uploads={tx} queued={queued} fit={fit} rejects={rejects}"
               .format_map(counts) + f" peak queue={peaks['depth']}")
        if counts["measured"]:
            two = counts["paired"] - counts["triple"] - counts["quad"]
            yield (f"multi-frame={counts['paired']}/{counts['measured']} "
                   f"two={two} three={counts['triple']} four={counts['quad']} "
                   f"partial final frame={counts['partial']}")
        else:
            yield "No uploads with batch counters"
    else:
        yield "No Dreamcast transmit reports"
    for k, n in samples.items():
        if n:
            yield f"{k} samples={n} mean~{totals[k]/n:.1f} us max={peaks[k]} us"
    if "slow" in counts:
        yield f"phases >=1 ms={counts['slow']} maxima (us) " + " ".join(
            f"{k}={peaks[k]}" for k in ("net", "dc_net", "vpn", "game", "dc", "aux", "log", "panel") if k in peaks)
    if bad:
        yield f"Incomplete or invalid reports skipped={bad}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, nargs="+")
    parser.add_argument("--start", default="", help="Inclusive log timestamp, e.g. 2026-01-01T14:30")
    parser.add_argument("--until", default="", help="Exclusive log timestamp in the same format")
    args = parser.parse_args()
    for path in args.logs:
        with path.open(encoding="utf-8-sig", errors="replace") as stream:
            print(path.name, *summarize(stream, args.start, args.until), sep="\n")
