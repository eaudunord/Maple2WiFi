"""Prepare a new, private patch server from the checked-in Direct catalog."""
import hashlib
import json
from pathlib import Path
import re
import secrets
import tempfile

from patch_service import NAMES, Service, developer_package

ROOT = Path(__file__).resolve().parent


def prepare(target):
    if target.exists():
        raise FileExistsError("Keep your existing pairing. Copy updated .m2w files into its packages folder.")
    catalog = ROOT / "firmware/catalog"
    header = (catalog / "catalog.h").read_text()
    abi = int(re.search(r"CATALOG_ABI (\d+)u", header)[1])
    expected = bytes(map(int, re.search(r"builtin_cat\[1536\]=\{([\d,]+)\}", header)[1].split(",")))

    def frames(name):
        text = (catalog / name).read_text()
        return [bytes(map(int, row.split(",")))[16:] for row in re.findall(r"\{([\d,]+)\}", text)]

    cycle = frames("cycle_frames.h")
    split = int(re.search(r"CYCLE_SPLIT (\d+)", (catalog / "cycle_frames.h").read_text())[1])
    parts = [b"".join(group) for group in (frames("patch_frames.h"), cycle[:split], cycle[split:])]
    with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
        root = Path(tmp) / "paired-patches"
        root.mkdir(mode=0o700)
        for name, data in zip(NAMES, parts):
            (root / name).write_bytes(data)
        (root / "abi.json").write_text(json.dumps(dict(id=abi, sizes=list(map(len, parts)))))
        (root / "whitelist.json").write_bytes((ROOT / "whitelist.json").read_bytes())
        (root / "patch.key").write_bytes(secrets.token_bytes(32))
        if Service(root).data[:1536] != expected:
            raise ValueError("Bundled catalog does not match the firmware")
        src = ROOT / "patches/packages"
        out = root / "packages"
        out.mkdir()
        for row in (src / "SHA256SUMS").read_text().splitlines():
            digest, name = row.split()
            if not re.fullmatch(r"[A-Za-z0-9_-]+\.m2w", name):
                raise ValueError("Invalid package name")
            data = (src / name).read_bytes()
            if hashlib.sha256(data).hexdigest() != digest or developer_package(src, data[16:48]) != data:
                raise ValueError("Invalid package " + name)
            (out / name).write_bytes(data)
        root.rename(target)


if __name__ == "__main__":
    try:
        prepare(ROOT / "paired-patches")
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
    print("Created paired-patches. Keep patch.key private.")
