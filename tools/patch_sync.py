"""Fetch a reviewed source snapshot. Never installs packages or executes author commands."""
import argparse
import json
import os
from pathlib import Path
import re
import tempfile
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, build_opener, Request

if __package__:
    from . import patch_manifest as m
else:
    import patch_manifest as m


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def download(url, limit):
    request = Request(url, headers={"Cache-Control": "no-cache"})
    with build_opener(NoRedirect).open(request, timeout=15) as response:
        data = response.read(limit + 1)
        m.require(response.status == 200 and len(data) <= limit, "Unexpected response or file too large")
        return data


def validate_url(url):
    parts = urlsplit(url)
    m.require(parts.hostname and not parts.username and not parts.password
              and not parts.query and not parts.fragment and parts.path.endswith("/manifest.json")
              and (parts.scheme == "https" or
                   (parts.scheme == "http" and parts.hostname in ("127.0.0.1", "::1", "localhost"))),
              "Use an HTTPS manifest URL or a loopback HTTP server")


def advance(index, history):
    """Keep per-variant history even across temporary delisting."""
    seen = history.copy()
    for row in index["patches"]:
        m.require(isinstance(row, dict), "Expected patch")
        ident = m.slug(row)
        fields = m.release_fields(row)
        release = fields["release"]
        previous = history.get(ident)
        if previous:
            m.require(previous["disc"] == row["disc_sha256"], "Variant changed disc identity")
            m.require(release >= previous["release"] or row["rollback"],
                      "Lower release requires an explicit rollback")
        known = dict(previous["known"]) if previous else {}
        key = str(release)
        m.require(known.get(key, row["sha256"]) == row["sha256"],
                  "Release number reused with different bytes")
        known[key] = row["sha256"]
        seen[ident] = dict(disc=row["disc_sha256"], release=release, known=known)
    return seen


def fetch(url, cache, get=download):
    validate_url(url)
    base = url.rsplit("/", 1)[0] + "/"
    state = cache / "current.json"
    old = m.read_json(state) if state.exists() else None
    m.require(not old or old["url"] == url, "Use a separate cache per source URL")
    raw = get(url, 65536)
    index = json.loads(raw.decode("utf-8"), object_pairs_hook=m.unique)
    m.require(isinstance(index, dict) and index.get("format") == "m2w-source-v1"
              and isinstance(index.get("patches"), list) and index["patches"], "Invalid source")
    generation = m.positive(index, "generation")
    digest = m.sha(raw)
    site = cache / digest
    if old:
        m.require(old["source"] == m.slug(index), "Source identity changed")
        m.require(generation >= old["generation"], "Stale manifest generation")
        if generation == old["generation"]:
            m.require(old["digest"] == digest, "Changed manifest requires a new generation")
            m.verify(site)
            return site
    for row in index["patches"]:
        m.require(isinstance(row, dict), "Expected patch entry")
        for key in ("sha256", "details_sha256", "disc_sha256"):
            m.require(re.fullmatch("[0-9a-f]{64}", m.text(row, key)), f"Invalid {key}")
    history = advance(index, old["history"] if old else {})
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        folder = Path(tmp) / "site"
        for sub in ("packages", "reports", "details"):
            (folder / sub).mkdir(parents=True)
        (folder / "manifest.json").write_bytes(raw)
        for row in index["patches"]:
            package = "packages/" + row["sha256"] + ".m2w"
            target = m.release_fields(row).get("url", package)
            m.require(target == row.get("url"), "Unexpected package URL")
            details = "details/" + row["details_sha256"] + ".json"
            report = m.text(row, "report")
            m.require(row.get("details") == details and re.fullmatch(r"reports/[a-f0-9]{64}\.md", report),
                      "Unexpected metadata path")
            for name, remote, limit in ((details, base + details, m.MAX_DETAILS),
                                        (report, base + report, 4*m.MAX_DETAILS),
                                        (package, base + target if target == package else target, 32768)):
                expected = Path(name).stem
                dest = folder / name
                if dest.exists():
                    continue
                prior = cache / old["digest"] / name if old else None
                data = b""
                if prior and prior.is_file() and prior.stat().st_size <= limit:
                    data = prior.read_bytes()
                if m.sha(data) != expected:
                    data = get(remote, limit)
                m.require(m.sha(data) == expected, f"Digest mismatch for {name}")
                dest.write_bytes(data)
        m.verify(folder)
        if site.exists():
            m.require((site / "manifest.json").read_bytes() == raw, "Snapshot conflict")
            m.verify(site)
        else:
            folder.rename(site)
        candidate = Path(tmp) / "current.json"
        candidate.write_bytes(m.encode(dict(url=url, source=index["id"], generation=generation,
                                            digest=digest, history=history)))
        os.replace(candidate, state)
    return site


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("url")
    parser.add_argument("cache", type=Path)
    args = parser.parse_args()
    try:
        site = fetch(args.url, args.cache)
        index = m.read_json(site / "manifest.json")
        print("Verified generation", index["generation"], "in", site)
        for row in index["patches"]:
            if row["rollback"]:
                print("ROLLBACK", row["rollback_reason"])
            print(row["id"], "release", row["release"], row["sha256"])
            print("Audit", site / row["report"])
    except (ValueError, OSError, KeyError, TypeError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
