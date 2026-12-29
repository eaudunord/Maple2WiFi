"""Build paired Direct firmware inputs and serve local Maple2WiFi bundles."""
import argparse
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import secrets
import struct
import zlib

NAMES = ("katana.bin", "play.bin", "web.bin")
QUERY = struct.Struct("<4sQI")
SIZE = 9216
FULL = 32768
DIRECTORY = 1536
ROW = struct.Struct("<9I28s")
KEYS = {"A": 1, "Y": 2, "X": 3}


def extended(root, base, config):
    """CAT1 remains byte-compatible. RES1 is fetched only by GET2 clients."""
    rows = config.get("residents", [])
    if len(rows) > 23:
        raise ValueError("Too many resident choices")
    data = bytearray(FULL)
    data[:SIZE] = base
    offset = SIZE + DIRECTORY
    used = set()
    for i, row in enumerate(rows):
        key = KEYS[row["button"]]
        label = row["label"]
        digest = row["sha256"]
        if not re.fullmatch(r"[ -~]{1,27}", label) or not re.fullmatch("[a-f0-9]{64}", digest):
            raise ValueError("Invalid label or resident digest")
        code = (root / (digest + ".bin")).read_bytes()
        ident = row["ip_crc"], row["size"], row["crc"], row["original"]
        entry = row["entry"]
        if (hashlib.sha256(code).hexdigest() != digest or not 0 < len(code) <= 5120
                or not 3988 <= ident[1] <= 6291456 or entry & 1
                or not 0x8c00c400 <= entry < 0x8c00c400 + len(code)
                or offset + len(code) > FULL or (ident[:3], key) in used):
            raise ValueError("Resident identity, length, slot or entry check failed")
        used.add((ident[:3], key))
        ROW.pack_into(data, SIZE+16+ROW.size*i, *ident, entry, zlib.crc32(code),
                      len(code), offset, key, label.encode("ascii"))
        data[offset:offset+len(code)] = code
        offset = (offset + len(code) + 3) & ~3
    struct.pack_into("<4sIII", data, SIZE, b"RES1", len(rows), offset,
                     zlib.crc32(data[SIZE+16:SIZE+DIRECTORY]))
    # Header marker and directory checksum are also carried in the CAT1 pages.
    struct.pack_into("<4sI", data, 28, b"RES1", zlib.crc32(data[SIZE:SIZE+DIRECTORY]))
    return bytes(data)


def publish(root, directory, button, label):
    """Install immutable payload first, then atomically replace the manifest."""
    manifest = json.loads((directory / "port.json").read_text())
    code = (directory / "port.bin").read_bytes()
    digest = hashlib.sha256(code).hexdigest()
    if manifest["resident_sha256"] != digest:
        raise ValueError("port.json and port.bin do not match")
    _, size, crc = manifest["1ST_READ.BIN"]["profile"][:3]
    row = dict(ip_crc=manifest["ip_crc"], size=size, crc=crc, original=manifest["primary_entry"],
               entry=manifest["entry"], sha256=digest, button=button, label=label)
    path = root / "whitelist.json"
    config = json.loads(path.read_text("utf8"))
    rows = config.setdefault("residents", [])
    for i, old in enumerate(rows):
        if all(old[k] == row[k] for k in ("ip_crc", "size", "crc", "button")):
            if old == row and (root / (digest + ".bin")).is_file():
                extended(root, bundle(root, config), config)
                return config["revision"]
            rows[i] = row
            break
    else:
        rows.append(row)
    config["revision"] += 1
    tmp = root / (digest + ".tmp")
    tmp.write_bytes(code)
    os.replace(tmp, root / (digest + ".bin"))
    extended(root, bundle(root, config), config)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(config, indent=2)+"\n", encoding="utf8")
    os.replace(tmp, path)
    return config["revision"]



def bundle(root, config=None):
    if config is None:
        config = json.loads((root / "whitelist.json").read_text("utf8"))
    games = config["games"]
    if not 0 < config["revision"] <= 0xffffffff or len(games) > 32:
        raise ValueError("Invalid revision or more than 32 games")
    parts = [(root / name).read_bytes() for name in NAMES]
    abi = json.loads((root / "abi.json").read_text())
    if [len(b) for b in parts] != abi["sizes"] or sum(map(len, parts)) > SIZE-1536:
        raise ValueError("Patch size changed. Rebuild the loader and firmware.")
    hashes = [zlib.crc32(b) for b in parts]
    if len(set(hashes)) != 3 or 0 in hashes:
        raise ValueError("Invalid patch identifiers")
    buf = bytearray(SIZE)
    struct.pack_into("<4s6I", buf, 0, b"CAT1", abi["id"], config["revision"], len(games), *hashes)
    seen = set()
    for i, (disc, product, size, checksum, patch) in enumerate(games):
        if not all(re.fullmatch(r"[ -~]{16}", s) for s in (disc, product)) or not re.fullmatch(r"[0-9a-fA-F]{8}", checksum):
            raise ValueError("Expected two 16-character identifiers and 8 hex digits")
        if not 3988 <= size <= 6291456:
            raise ValueError("Unsupported executable size")
        ident = disc, product, size, int(checksum, 16)
        if ident in seen:
            raise ValueError("Duplicate game")
        seen.add(ident)
        if patch == "chuchu" and ident != ("743C GD-ROM1/1  ", "MK-51049  V1.007", 0x176160, 0x83e2ca42):
            raise ValueError("ChuChu overlay requires its exact release")
        struct.pack_into("<16s16sIII", buf, 128+i*44, disc.encode(), product.encode(),
                         size, ident[3], {"katana": 1, "chuchu": 2}[patch])
    payload = b"".join(parts)
    buf[1536:1536+len(payload)] = payload
    return bytes(buf)


def prepare(build, root):
    root.mkdir(parents=True, exist_ok=True)
    header = (build / "driver.h").read_text()
    driver = bytes(map(int, re.findall(r"\d+", header.split("driver[] = {")[1].split("};")[0])))
    parts = [driver, (build / "play.bin").read_bytes(), (build / "web.bin").read_bytes()]
    sizes = list(map(len, parts))
    abi = zlib.crc32((header.split("#ifndef")[0].split("#define DRIVER_CRC")[0] +
                      header.split("#endif")[-1] + str(sizes)).encode())
    for name, part in zip(NAMES, parts):
        (root / name).write_bytes(part)
    (root / "abi.json").write_text(json.dumps(dict(id=abi, sizes=sizes)))
    if not (root / "whitelist.json").exists():
        (root / "whitelist.json").write_bytes(Path(__file__).with_name("whitelist.json").read_bytes())
    key = root / "patch.key"
    if not key.exists():
        key.write_bytes(secrets.token_bytes(32))
    if key.stat().st_size != 32:
        raise ValueError("Bad patch.key")
    def array(data):
        return "{" + ",".join(map(str, data)) + "}"
    cat = bundle(root)
    (build / "catalog.h").write_text(
        f"#pragma once\n#define CATALOG_ABI {abi}u\nstatic const unsigned char builtin_cat[1536]={array(cat[:1536])};\n"
        f"static const unsigned part_sizes[3]={array(sizes)};\n")
    (build / "private_update.h").write_text(
        f"static const unsigned char update_key[32]={array(key.read_bytes())};\n")


def developer_package(folder, identity):
    """One active package per image. Refuse ambiguity instead of using directory order."""
    found = None
    for path in folder.glob("*"):
        if path.suffix.lower() != ".m2w" or not path.is_file():
            continue
        with path.open("rb") as f:
            header = f.read(128)
            if header[16:48] != identity:
                continue
            if found is not None:
                raise ValueError("Multiple packages for this image")
            data = header + f.read(FULL - 127)
        if len(data) <= 128 or len(data) > FULL or data[:4] not in (b"MWP1", b"MRL1"):
            raise ValueError("Invalid package")
        size, length, count = struct.unpack_from("<III", data, 4)
        if not 3988 <= size <= 6291456 or length != len(data) or header[127] or not header[80]:
            raise ValueError("Invalid package header")
        if data[:4] == b"MRL1":
            if length > 16512 or count & 1 or count >= length-128 or hashlib.sha256(data[128:]).digest()!=data[48:80]:
                raise ValueError("Invalid resident")
        else:
            pos, end = 128, 0
            if not count:
                raise ValueError("Empty patch")
            for _ in range(count):
                if pos+8 > length:
                    raise ValueError("Missing edit")
                off, n = struct.unpack_from("<II", data, pos)
                pos += 8+n
                if not n or off < end or off+n > size or pos > length:
                    raise ValueError("Bad edit range")
                end = off+n
            if pos != length:
                raise ValueError("Trailing data")
        found = data
    return found


class Service:
    def __init__(self, root, package_dir=None):
        self.key = (root / "patch.key").read_bytes()
        if len(self.key) != 32:
            raise ValueError("Invalid pairing key")
        self.root = root
        self.package_dir = root / "packages" if package_dir is None else package_dir
        if package_dir is not None and not self.package_dir.is_dir():
            raise ValueError("Package override directory does not exist")
        self.nonce = None
        self.package_session = None
        self.reload()

    def reload(self):
        config = json.loads((self.root / "whitelist.json").read_text("utf8"))
        base = bundle(self.root, config)
        full = extended(self.root, base, config)
        self.data, self.full = base, full
        self.revision = struct.unpack_from("<I", self.data, 8)[0]

    def reply(self, packet):
        if len(packet)==48 and packet[:4]==b"GET3":
            nonce, ident = packet[4:12], packet[16:]
            index = struct.unpack_from("<I",packet,12)[0]
            if index >= FULL//1024:
                return
            if not index and self.package_session != (nonce,ident):
                self.package_session = (nonce,ident)
                try:
                    self.package = developer_package(self.package_dir,ident)
                except (OSError,ValueError) as exc:
                    print("Package rejected",exc,flush=True)
                    self.package = None
            if self.package_session != (nonce,ident):
                return
            if self.package is None:
                return b"NONE"+packet[4:16]
            data = self.package.ljust(FULL,bytes(1))
            tag = hmac.digest(self.key,b"GET3"+nonce+ident+data,"sha256") if index==31 else b""
            return b"PUT3"+packet[4:16]+data[index*1024:(index+1)*1024]+tag
        if len(packet) != QUERY.size:
            return
        magic, nonce, index = QUERY.unpack(packet)
        if magic not in (b"GET1", b"GET2"):
            return
        if index == 0 and nonce != self.nonce:
            try:
                self.reload()
            except (OSError, KeyError, TypeError, ValueError, struct.error) as exc:
                print("Invalid patch update, retaining last valid bundle:", exc, flush=True)
            self.nonce = nonce
        data = self.full if magic == b"GET2" else self.data
        if index >= len(data)//1024:
            return
        tag = hmac.digest(self.key, packet[4:12] + data, hashlib.sha256) if index == len(data)//1024-1 else b""
        return b"PUT" + packet[3:] + data[index*1024:(index+1)*1024] + tag


if __name__ == "__main__":
    import sys
    if sys.argv[1:2] == ["publish"]:
        parser = argparse.ArgumentParser()
        parser.add_argument("root", type=Path)
        parser.add_argument("directory", type=Path)
        parser.add_argument("button", choices=KEYS)
        parser.add_argument("label")
        args = parser.parse_args(sys.argv[2:])
        print("Revision", publish(args.root, args.directory, args.button, args.label))
        sys.exit()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    prepare(args.build, args.root)
