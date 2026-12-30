"""Sign and fetch Maple2WiFi firmware releases. Never queues an OTA update."""
import argparse
import getpass
import json
import os
from pathlib import Path
import re
import struct
import tempfile

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey

import ota_service
from tools.patch_manifest import encode, positive, read_json, require, sha, text, unique
from tools.patch_sync import download, validate_url


FORMAT = "m2w-firmware-v1"
TARGET = "pico2_w"
LAYOUT = "M2W-DUAL1-01"
LIMIT = (732 * 4 + 50) * 512
NAME = "Maple2WiFi.uf2"


def check_image(data):
    require(0 < len(data) <= LIMIT and data[544:800] == ota_service.DUAL_PT,
            "Expected a public dual-boot installer")
    require(struct.unpack_from("<I", data, len(data)-500)[0] == ota_service.BASE + 0x339f00,
            "Expected public installer without private bundle")
    _, layout = ota_service.dual_application(data)
    require(layout == ota_service.DUAL, "Unexpected OTA layout")


def package_url(release):
    require(isinstance(release, dict) and release.get("format") == FORMAT
            and release.get("board") == TARGET and release.get("layout") == LAYOUT,
            "Unsupported firmware target")
    positive(release, "generation")
    positive(release, "release")
    if "minimum_loader" in release or "recommended_loader" in release:
        require(positive(release,"minimum_loader") <= positive(release,"recommended_loader") <= 0xffffffff,
                "Invalid game loader requirement")
    text(release, "version", 64)
    text(release, "notes", 2048)
    require(type(release.get("rollback")) is bool, "Missing rollback policy")
    if release["rollback"]:
        text(release, "rollback_reason", 256)
    else:
        require("rollback_reason" not in release, "Unexpected rollback reason")
    require(positive(release, "bytes") <= LIMIT and re.fullmatch("[a-f0-9]{64}", text(release, "sha256")),
            "Invalid firmware digest or size")
    repo = text(release, "repo")
    require(re.fullmatch(r"[A-Za-z0-9_-]+/[A-Za-z0-9_-][A-Za-z0-9_.-]*", repo), "Invalid repo")
    if "tag" in release:
        tag = text(release, "tag")
        require("commit" not in release and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]*", tag),
                "Expected a single tag")
        ref = "refs/tags/" + tag
    else:
        ref = text(release, "commit")
        require(re.fullmatch("[0-9a-f]{40}", ref), "Expected full commit SHA")
    return f"https://raw.githubusercontent.com/{repo}/{ref}/firmware/{NAME}"


def message(release):
    return b"m2w-firmware-v1\0" + json.dumps(
        release, ensure_ascii=False, sort_keys=True, separators=(",", ":"), allow_nan=False).encode()


def sign(config, data, key):
    check_image(data)
    fields = {"generation", "release", "version", "notes", "repo", "commit",
              "tag", "rollback", "rollback_reason", "minimum_loader", "recommended_loader"}
    require(isinstance(config, dict) and config.keys() <= fields, "Unexpected author field")
    app = bytes(ota_service.dual_application(data)[0])
    if b"M2WPAIR1" in app or "minimum_loader" in config:
        require(app.count(b"M2WPAIR1")==1, "Missing firmware loader contract")
        offset = app.index(b"M2WPAIR1")
        require(offset>=4096 and offset%4==0 and offset+16<=len(app), "Misplaced firmware loader contract")
        number, minimum = struct.unpack_from("<II",app,offset+8)
        require(number==config["release"] and minimum==config.get("minimum_loader",0),
                "Compiled release or loader requirement differs from manifest")
        require(not minimum or len(app)<=644*1024, "Firmware overlaps reserved loader storage")
    release = dict(config, format=FORMAT, board=TARGET, layout=LAYOUT,
                   bytes=len(data), sha256=sha(data))
    release["url"] = package_url(release)
    return encode(dict(firmware=release, signature=key.sign(message(release)).hex()))


def fetch(url, cache, public, get=download):
    validate_url(url)
    raw = get(url, 16384)
    doc = json.loads(raw.decode(), object_pairs_hook=unique)
    require(isinstance(doc, dict) and doc.keys() == {"firmware", "signature"}, "Expected firmware feed")
    release = doc["firmware"]
    try:
        public.verify(bytes.fromhex(text(doc, "signature")), message(release))
    except InvalidSignature as exc:
        raise ValueError("Invalid firmware signature") from exc
    target = package_url(release)
    require(target == release.get("url"), "Wrong firmware URL")
    fingerprint = sha(public.public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw))
    state = cache / "current.json"
    old = read_json(state) if state.exists() else None
    generation, number = release["generation"], release["release"]
    digest = release["sha256"]
    manifest_hash = sha(message(release))
    known = {}
    if old is not None:
        require(old["publisher"] == fingerprint and old["url"] == url, "Use a dedicated cache per feed")
        require(generation > old["generation"] or
                (generation == old["generation"] and manifest_hash == old["manifest"]),
                "Stale or conflicting firmware generation")
        require(number >= old["release"] or release["rollback"], "Unmarked firmware downgrade")
        known = old["known"]
    require(known.get(str(number), digest) == digest, "Firmware release number reused")
    known[str(number)] = digest
    folder = cache / digest
    path = folder / NAME
    if path.exists():
        data = path.read_bytes()
    else:
        data = get(target, release["bytes"])
    require(len(data) == release["bytes"] and sha(data) == digest, "Firmware digest or size mismatch")
    check_image(data)
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        candidate = Path(tmp) / NAME
        if not path.exists():
            candidate.write_bytes(data)
            os.replace(candidate, path)
        candidate.write_bytes(raw)
        os.replace(candidate, folder / "manifest.json")
        candidate.write_bytes(encode(dict(url=url, publisher=fingerprint, manifest=manifest_hash,
                                          generation=generation, release=number, known=known)))
        os.replace(candidate, state)
    return release, path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    publish = commands.add_parser("sign")
    for arg in ("config", "installer", "private_key", "output"):
        publish.add_argument(arg, type=Path)
    sync = commands.add_parser("fetch")
    sync.add_argument("url")
    sync.add_argument("public_key", type=Path)
    sync.add_argument("cache", type=Path)
    args = parser.parse_args()
    try:
        if args.action == "sign":
            password = getpass.getpass("Signing key passphrase: ").encode()
            key = serialization.load_pem_private_key(args.private_key.read_bytes(), password=password)
            require(isinstance(key, Ed25519PrivateKey), "Expected Ed25519 signing key")
            raw = sign(read_json(args.config), args.installer.read_bytes(), key)
            with args.output.open("xb") as out:
                out.write(raw)
            print("Signed", args.output)
        else:
            key = serialization.load_pem_public_key(args.public_key.read_bytes())
            require(isinstance(key, Ed25519PublicKey), "Expected Ed25519 verification key")
            release, path = fetch(args.url, args.cache, key)
            if release["rollback"]:
                print("ROLLBACK", release["rollback_reason"])
            print("Verified", release["version"], release["sha256"], release["notes"])
            print("Downloaded only. OTA has not been queued.", path)
    except (OSError, ValueError, TypeError, KeyError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
