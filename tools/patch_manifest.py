"""Build a static patch source locally. No network, keys or game images required."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile


def require(condition, message):
    if not condition:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encode(value):
    return (json.dumps(value, ensure_ascii=False, allow_nan=False, indent=2) + "\n").encode()


def unique(pairs):
    obj = {}
    for key, value in pairs:
        require(key not in obj, f"Duplicate JSON key {key}")
        obj[key] = value
    return obj


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)


def text(obj, key, limit=128):
    value = obj.get(key)
    require(isinstance(value, str) and value.strip() and value.isprintable()
            and len(value.encode()) <= limit, f"Check {key} (1ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã¢â‚¬Å“{limit} UTF-8 bytes)")
    return value


def slug(obj):
    value = text(obj, "id", 64)
    require(re.fullmatch(r"[a-z0-9][a-z0-9._-]*", value), f"Invalid id {value}")
    return value


def package(path):
    require(not path.is_symlink() and path.is_file() and 128 < path.stat().st_size <= 32768,
            f"Expected a regular .m2w file of 129ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã¢â‚¬Å“32768 bytes: {path.name}")
    data = path.read_bytes()
    kind, size, length, field, disc, digest, label = struct.unpack_from("<4sIII32s32s48s", data)
    title = label.split(b"\0", 1)[0]
    require(kind in (b"MRL1", b"MWP1") and length == len(data) and 3988 <= size <= 6291456
            and title and not label[-1] and all(32 <= c <= 126 for c in title),
            f"Invalid package header: {path.name}")
    info = dict(format=kind.decode(), disc_sha256=disc.hex(), boot_bytes=size,
                label=title.decode(), bytes=length, sha256=sha(data))
    if kind == b"MRL1":
        count = length - 128
        require(count <= 16384 and field < count and field % 2 == 0
                and hashlib.sha256(data[128:]).digest() == digest, "Invalid MRL1 payload")
        info.update(payload_bytes=count, entry=f"0x{0x8c004000+field:08x}",
                    staging_start="0x8c004000", staging_end="0x8c008000")
    else:
        edits = []
        pos, end = 128, 0
        for _ in range(field):
            require(pos + 8 <= length, "Truncated MWP1 record")
            offset, n = struct.unpack_from("<II", data, pos)
            pos += 8 + n
            require(offset >= end and n and offset+n <= size and pos <= length,
                    "Invalid MWP1 write")
            end = offset + n
            edits.append(dict(offset=offset, bytes=n))
        require(edits and pos == length, "Invalid MWP1 record count")
        info.update(writes=edits, patched_boot_sha256=digest.hex())
    return data, info


def draft(folder, source_id, name):
    patches = []
    for path in sorted(folder.glob("*.m2w")):
        _, info = package(path)
        patches.append(dict(file=path.name, sha256=info["sha256"], id=path.stem.lower(), release=1, rollback=False,
                            title=info["label"], region="", revision="", version="",
                            author="", description="", boot="", files=[],
                            resident_hook=None, hook_evidence="", memory=None,
                            build=dict.fromkeys(BUILD_FIELDS, ""),
                            verification=dict.fromkeys(CHECKS, "Untested"),
                            write_reasons={str(w["offset"]): "" for w in info.get("writes", [])}))
    require(patches, "No .m2w files found")
    result = dict(generation=1, id=source_id, name=name, patches=patches)
    slug(result)
    text(result, "name")
    return result


def address_range(row):
    require(isinstance(row, dict), "Expected a memory range")
    start, end = (text(row, k, 10) for k in ("start", "end"))
    require(all(re.fullmatch(r"0x[0-9a-fA-F]{8}", v) for v in (start, end)),
            "Addresses must use 0x plus eight hex digits")
    a, b = int(start, 16), int(end, 16)
    require(0x8c000000 <= a < b <= 0x8d000000, "Use cached main RAM addresses")
    return a, b


def memory_report(phases, hook):
    require(isinstance(hook, list), "Review resident_hook (use [] only if no persistent hook)")
    require(isinstance(phases, dict), "Declare additional memory by phase, or {} for none")
    fixed = []
    for row in hook:
        a, b = address_range(row)
        require(all(b <= lo or a >= hi for lo, hi in fixed), "Overlap in resident_hook")
        fixed.append((a, b))
    hook_bytes = sum(hi-lo for lo, hi in fixed)
    peak = hook_bytes
    for phase, ranges in phases.items():
        require(re.fullmatch(r"[a-z][a-z0-9_-]{0,31}", phase)
                and isinstance(ranges, list) and ranges, "Invalid memory phase")
        spans = fixed.copy()
        for row in ranges:
            a, b = address_range(row)
            text(row, "purpose", 256)
            require(all(b <= lo or a >= hi for lo, hi in spans), f"Overlap in {phase}")
            spans.append((a, b))
        peak = max(peak, sum(hi-lo for lo, hi in spans))
    return hook_bytes, peak


MAX_DETAILS = 1024 * 1024
BUILD_FIELDS = ("source", "revision", "tools", "command")
CHECKS = ("static", "host", "emulator", "hardware")


def validate_audit(patch, info):
    for key, fields in (("build", BUILD_FIELDS), ("verification", CHECKS)):
        section = patch.get(key)
        require(isinstance(section, dict), f"Declare {key}")
        for field in fields:
            text(section, field, 2048)
    for row in patch["files"]:
        require(re.fullmatch("[0-9a-f]{64}", text(row, "original_sha256")),
                "Expected the original file SHA-256")
        text(row, "representation", 256)
    reasons = patch.get("write_reasons", {})
    offsets = {str(w["offset"]) for w in info.get("writes", [])}
    require(isinstance(reasons, dict) and reasons.keys() == offsets,
            "Match write_reasons to the package offsets")
    for offset in offsets:
        text(reasons, offset, 512)


def plain(value):
    # Render publisher strings as text, even in Markdown table cells.
    return "".join(f"&#{ord(c)};" if c in r"\|`*[]{}<>!&~" else c for c in value)


def audit(details):
    pkg = details["package"]
    lines = [f'# {plain(details["title"])} ({plain(details["region"])}, {plain(details["revision"])})',
             "", f'Patch {plain(details["id"])} v{plain(details["version"])} by {plain(details["author"])}',
             "", f'Release {details["release"]}']
    if details["rollback"]:
        lines.extend(["", "**Rollback** " + plain(details["rollback_reason"])])
    lines.extend(["", plain(details["description"]), "", "## Permanent hook", "",
             f'{details["resident_hook_bytes"]} bytes in the permanent hook, {details["resident_bytes"]} bytes peak including the hook.',
             "", "| Reservation | Start | End (exclusive) | Bytes |", "|---|---|---|---:|"])

    def span(name, row):
        start, end = address_range(row)
        lines.append(f'| {plain(name)} | `{row["start"]}` | `{row["end"]}` | {end-start} |')

    for row in details["resident_hook"]:
        span("Permanent hook", row)
    if not details["resident_hook"]:
        lines.append("| No permanent hook declared | - | - | 0 |")
    lines.extend(["", plain(details["hook_evidence"]), "", "## Reported verification", ""])
    for key in CHECKS:
        lines.append(f'- **{key.title()}** {plain(details["verification"][key])}')
    for phase, rows in details["memory"].items():
        lines.extend(["", "## Additional RAM during " + plain(phase), "",
                      "| Purpose | Start | End (exclusive) | Bytes |", "|---|---|---|---:|"])
        for row in rows:
            span(row["purpose"], row)
    lines.extend(["", "## Files and changes", ""])
    for row in details["files"]:
        lines.extend([f'- **{plain(row["path"])}** {plain(row["change"])}',
                      f'  - {plain(row["representation"])} SHA-256 `{row["original_sha256"]}`'])
    if pkg["format"] == "MWP1":
        lines.extend(["", "Boot file writes to " + plain(details["boot"]), "",
                      "| Offset (bytes) | Bytes | Reason |", "|---|---:|---|"])
        for w in pkg["writes"]:
            reason = details["write_reasons"][str(w["offset"])]
            lines.append(f'| `0x{w["offset"]:08x}` | {w["bytes"]} | {plain(reason)} |')
        lines.extend(["", f'Expected patched boot SHA-256 `{pkg["patched_boot_sha256"]}`'])
    else:
        lines.extend(["", f'Loader staging only `[{pkg["staging_start"]}, {pkg["staging_end"]})`, '
                      f'entry `{pkg["entry"]}`, payload {pkg["payload_bytes"]} bytes.'])
    lines.extend(["", "## Reproduce", "",
                  f'- Disc SHA-256 (IP.BIN followed by boot file) `{pkg["disc_sha256"]}`',
                  f'- {pkg["format"]} package ({pkg["bytes"]} bytes) SHA-256 `{pkg["sha256"]}`'])
    for key in BUILD_FIELDS:
        # Keep shell commands literal and copyable, including Markdown punctuation.
        lines.extend(["", "### " + key.title(), "", "    " + details["build"][key]])
    return ("\n".join(lines)+"\n").encode()


def entry(folder, patch):
    require(isinstance(patch, dict), "Expected a patch object")
    filename = text(patch, "file")
    require(re.fullmatch(r"[A-Za-z0-9_-]+\.m2w", filename), "Use a simple .m2w filename")
    return artifacts(patch, *package(folder / filename))


def positive(obj, key):
    value = obj.get(key)
    require(type(value) is int and 0 < value <= 0xffffffff, f"Invalid {key}")
    return value


def release_fields(patch):
    fields = dict(release=positive(patch, "release"), rollback=patch.get("rollback"))
    require(type(fields["rollback"]) is bool, "Specify rollback as true or false")
    if fields["rollback"]:
        fields["rollback_reason"] = text(patch, "rollback_reason", 256)
    else:
        require("rollback_reason" not in patch, "Remove rollback_reason for a normal release")
    if "github" in patch:
        g = patch["github"]
        require(isinstance(g, dict), "Expected github object")
        repo = text(g, "repo")
        path = text(g, "path", 256)
        require(re.fullmatch(r"[A-Za-z0-9_-]+/[A-Za-z0-9_-][A-Za-z0-9_.-]*", repo)
                and re.fullmatch(r"(?:[A-Za-z0-9_-]+/)*[A-Za-z0-9_-]+\.m2w", path),
                "Invalid GitHub repository or package path")
        if "tag" in g:
            tag = text(g, "tag")
            require("commit" not in g and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", tag),
                    "Use one simple GitHub tag")
            ref = "refs/tags/" + tag
        else:
            ref = text(g, "commit")
            require(re.fullmatch("[a-f0-9]{40}", ref), "Expected a Git commit SHA")
        fields["github"] = g
        fields["url"] = f"https://raw.githubusercontent.com/{repo}/{ref}/{path}"
    return fields


def artifacts(patch, data, info):
    ident = slug(patch)
    require(info["sha256"] == patch.get("sha256"), "Package changed, review the metadata")
    for key in ("title", "region", "revision", "author", "boot"):
        text(patch, key)
    text(patch, "version", 32)
    text(patch, "description", 2048)
    files = patch.get("files")
    require(isinstance(files, list) and files, "List the affected files")
    names = set()
    for row in files:
        require(isinstance(row, dict), "Expected a file description")
        name = text(row, "path").upper()
        require(name not in names and not any(p in ("", ".", "..") for p in name.split("/"))
                and ":" not in name and "\\" not in name, "Use unique disc-relative paths")
        names.add(name)
        text(row, "change", 512)
    require(patch["boot"].upper() in names, "Include the boot file")
    hook = patch.get("resident_hook")
    hook_bytes, peak = memory_report(patch.get("memory"), hook)
    text(patch, "hook_evidence", 1024)
    require(peak or info["format"] != "MRL1", "Describe the MRL1 runtime footprint")
    validate_audit(patch, info)
    release = release_fields(patch)
    details = {k: v for k, v in patch.items() if k not in ("file", "sha256")}
    details.update(package=info, resident_hook_bytes=hook_bytes, resident_bytes=peak)
    report = audit(details)
    report_path = "reports/" + sha(report) + ".md"
    raw = encode(details)
    require(len(raw) <= MAX_DETAILS, "Details exceed 1 MiB")
    digest = sha(raw)
    path = "packages/" + info["sha256"] + ".m2w"
    meta = "details/" + digest + ".json"
    row = dict(id=ident, title=patch["title"], version=patch["version"],
                disc_sha256=info["disc_sha256"], bytes=len(data), sha256=info["sha256"],
                resident_hook=[dict(start=r["start"], end=r["end"]) for r in hook],
                resident_hook_bytes=hook_bytes, resident_bytes=peak,
                url=path, report=report_path, details=meta, details_sha256=digest)
    row.update(release)
    return row, {path: data, meta: raw, report_path: report}


def build(folder, destination):
    config = read_json(folder / "source.json")
    require(isinstance(config, dict), "Expected a source object")
    index = dict(format="m2w-source-v1", generation=positive(config, "generation"), id=slug(config), name=text(config, "name"), patches=[])
    rows = config.get("patches")
    require(isinstance(rows, list) and rows, "Expected a nonempty patches array")
    require(not destination.exists(), "Choose a new output directory")
    seen = set()
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        output = Path(tmp) / "site"
        (output / "packages").mkdir(parents=True)
        (output / "details").mkdir()
        (output / "reports").mkdir()
        for i, patch in enumerate(rows):
            try:
                row, files = entry(folder, patch)
                for name, data in files.items():
                    (output / name).write_bytes(data)
                require(row["id"] not in seen, "Duplicate patch id")
                seen.add(row["id"])
                index["patches"].append(row)
            except ValueError as exc:
                raise ValueError(f"Patch {i+1}: {exc}") from exc
        raw = encode(index)
        require(len(raw) <= 65536, "Index exceeds the draft 64 KiB limit")
        (output / "manifest.json").write_bytes(raw)
        output.rename(destination)
    return index


def local_file(site, name, limit):
    path = site / name
    require(not path.is_symlink() and path.is_file() and path.resolve().is_relative_to(site.resolve())
            and path.stat().st_size <= limit, f"Invalid local file {name}")
    return path


def verify(site):
    """Check a local snapshot. Only open paths derived from validated hashes."""
    index = read_json(local_file(site, "manifest.json", 65536))
    require(isinstance(index, dict) and index.get("format") == "m2w-source-v1",
            "Unsupported source format")
    positive(index, "generation")
    slug(index)
    text(index, "name")
    rows = index.get("patches")
    require(isinstance(rows, list) and rows, "Expected patches")
    checked = {}
    for row in rows:
        require(isinstance(row, dict), "Expected index entry")
        ident = slug(row)
        require(ident not in checked, "Duplicate patch id")
        for key in ("sha256", "details_sha256"):
            require(re.fullmatch("[0-9a-f]{64}", text(row, key)), f"Invalid {key}")
        meta = "details/" + row["details_sha256"] + ".json"
        details = read_json(local_file(site, meta, MAX_DETAILS))
        require(isinstance(details, dict), "Invalid details")
        filename = "packages/" + row["sha256"] + ".m2w"
        data, info = package(local_file(site, filename, 32768))
        patch = dict(details, sha256=row["sha256"])
        expected, files = artifacts(patch, data, info)
        require(json.dumps(row, sort_keys=True) == json.dumps(expected, sort_keys=True), f"Index disagrees with details for {ident}")
        for name, raw in files.items():
            if name != filename:
                require(local_file(site, name, len(raw)).read_bytes() == raw,
                        f"Stale or inconsistent {name}")
        checked[ident] = data
    return checked


def stage(choices, destination):
    """Export explicit local selections into a fresh paired-server directory."""
    require(not destination.exists(), "Choose a new output directory")
    approved = {}
    snapshots = {}
    for location, ident, digest in choices:
        site = Path(location).resolve()
        if (site / "current.json").is_file() and not (site / "manifest.json").exists():
            state = read_json(site / "current.json")
            require(isinstance(state, dict) and re.fullmatch("[0-9a-f]{64}", text(state, "digest")),
                    "Invalid cache pointer")
            site = site / state["digest"]
            require(sha(local_file(site, "manifest.json", 65536).read_bytes()) == state["digest"],
                    "Cache manifest changed")
        if site not in snapshots:
            snapshots[site] = verify(site)
        data = snapshots[site].get(ident)
        require(data is not None and sha(data) == digest, f"Missing or changed selection {ident}")
        disc = data[16:48].hex()
        prefix = disc[:8]
        require(prefix not in approved, f"Duplicate disc or SD prefix collision {prefix}")
        approved[prefix] = data
    require(approved, "Choose at least one package")
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        output = Path(tmp) / "packages"
        output.mkdir()
        for prefix, data in approved.items():
            (output / (prefix + ".m2w")).write_bytes(data)
        output.rename(destination)
    return len(approved)


def resolve(disc, sources, pin=None):
    """Preview selection from local indexes. The caller supplies enabled sources in order.

    Use the user's local source handle, never an identity claimed by a publisher.
    Return all matches from the winning source so callers can present a choice.
    """
    require(re.fullmatch("[0-9a-f]{64}", disc), "Use a full lowercase disc SHA-256")
    for handle, index in sources:
        if pin is not None and handle != pin[0]:
            continue
        require(index.get("format") == "m2w-source-v1", "Unsupported source format")
        matches = [p for p in index["patches"] if p["disc_sha256"] == disc
                   and (pin is None or pin[1] == p["id"])]
        if matches:
            return handle, matches
    return None, []


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    init = commands.add_parser("draft", help="Create source.json next to the packages")
    init.add_argument("folder", type=Path)
    init.add_argument("--id", required=True)
    init.add_argument("--name", required=True)
    publish = commands.add_parser("build", help="Validate and create a new static directory")
    publish.add_argument("folder", type=Path)
    publish.add_argument("output", type=Path)
    check = commands.add_parser("verify", help="Check a local source snapshot and its audit reports")
    check.add_argument("site", type=Path)
    export = commands.add_parser("stage", help="Prepare a new folder for the paired server")
    export.add_argument("output", type=Path)
    export.add_argument("--choose", nargs=3, action="append", required=True,
                        metavar=("SITE", "ID", "SHA256"))
    args = parser.parse_args()
    try:
        if args.command == "draft":
            config = draft(args.folder, args.id, args.name)
            target = args.folder / "source.json"
            with target.open("xb") as f:
                f.write(encode(config))
            print("Complete the metadata in", target)
        elif args.command == "verify":
            for ident, data in verify(args.site).items():
                print(ident, sha(data))
        elif args.command == "stage":
            print(stage(args.choose, args.output), "packages staged in", args.output)
        else:
            index = build(args.folder, args.output)
            print(len(index["patches"]), "patches in", args.output / "manifest.json")
    except (ValueError, OSError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
