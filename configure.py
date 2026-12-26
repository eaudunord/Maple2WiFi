"""Create private Pico 2 W firmware locally using only the Python standard library."""
import argparse
import getpass
import hashlib
import ipaddress
from pathlib import Path
import struct
import tempfile
import warnings

ROOT = Path(__file__).resolve().parent
DIST = ROOT / "dist"
TEMPLATES = ROOT / "firmware" / "templates"
MODES = {
    "direct": ("QuakeIII-Direct-template.uf2", "PRIVATE-QuakeIII-Direct.uf2",
               b"MAPLE-DIRECT-01\0", "2990ce04c38b7412c425ccc24e7864d53ef3974a39cae9d9ca0de926ef55228a"),
    "bridge": ("maple_net-template.uf2", "PRIVATE-Pico2W.uf2",
               b"MAPLE-NET-CFG01\0", "fdbd48fdff07487af38488b67c4a83330e2dd50909d6edafc8692321416c9595"),
}
FIELDS = struct.Struct("33s65s16s")


def positions(raw, marker, length=FIELDS.size):
    """Map reserved flash bytes to file offsets, skipping UF2 block headers."""
    if not raw or len(raw) % 512:
        raise ValueError("Truncated UF2")
    flash = bytearray()
    blocks = []
    for i in range(0, len(raw), 512):
        a, b, flags, addr, size, index, total, family = struct.unpack_from("<8I", raw, i)
        if (a, b) != (0x0a324655, 0x9e5d5157) or size != 256 or raw[i+508:i+512] != b"0o\xb1\x0a":
            raise ValueError("Invalid UF2")
        if family == 0xe48bff59:
            if addr != 0x10000000 + len(flash):
                raise ValueError("Non-contiguous flash")
            blocks.append(i + 32)
            flash.extend(raw[i+32:i+288])
    if flash.count(marker) != 1:
        raise ValueError("Wrong firmware type")
    start = flash.index(marker) + len(marker)
    if start + length > len(flash):
        raise ValueError("Incomplete settings area")
    return [blocks[j // 256] + j % 256 for j in range(start, start + length)]


def prepare(mode, custom=None):
    name, _, marker, digest = MODES[mode]
    raw = (custom or TEMPLATES / name).read_bytes()
    if custom is None and hashlib.sha256(raw).hexdigest() != digest:
        raise ValueError("Bundled template changed. Extract a fresh copy of the project.")
    offsets = positions(raw, marker)
    if any(raw[i] for i in offsets):
        raise ValueError("Template already contains settings")
    return raw, offsets


def personalize(raw, offsets, ssid, password, address):
    s, p = ssid.encode(), password.encode()
    if not 1 <= len(s) <= 32 or not 8 <= len(p) <= 63 or b"\0" in s + p:
        raise ValueError("Use 1-32 bytes for SSID and 8-63 bytes for the WPA2 passphrase")
    fields = FIELDS.pack(s, p, str(ipaddress.IPv4Address(address)).encode())
    out = bytearray(raw)
    for i, value in zip(offsets, fields):
        out[i] = value
    if bytes(out[i] for i in offsets) != fields:
        raise ValueError("Configuration verification failed")
    return out


def save(path, data):
    path.parent.mkdir(exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        tmp = Path(f.name)
    try:
        tmp.write_bytes(data)
        if tmp.read_bytes() != data:
            raise OSError("Firmware verification failed")
        tmp.replace(path)
    finally:
        if tmp.exists():
            tmp.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", nargs="?", choices=MODES)
    parser.add_argument("--afo-server", type=ipaddress.IPv4Address, help="Override Alien Front Online server IPv4 address")
    parser.add_argument("--dns", help="Direct mode DNS IPv4 address")
    parser.add_argument("--reuse-wifi", action="store_true", help="Use Wi-Fi settings from a previous bridge setup for direct mode")
    parser.add_argument("--template", type=Path, help="Use a trusted local build instead of the bundled template")
    args = parser.parse_args()
    mode = args.mode
    if not mode:
        choice = input("1. Direct Wi-Fi (Quake III / Alien Front Online)\n2. DreamPi bridge\nChoose 1 or 2 [1]: ").strip()
        mode = {"": "direct", "1": "direct", "2": "bridge"}.get(choice)
        if not mode:
            raise ValueError("Choose 1 or 2")
    if mode == "bridge" and (args.dns is not None or args.reuse_wifi or args.afo_server):
        parser.error("--dns, --afo-server and --reuse-wifi require direct mode")
    raw, offsets = prepare(mode, args.template)
    if args.reuse_wifi:
        _, previous, marker, _ = MODES["bridge"]
        old = (DIST / previous).read_bytes()
        s, p, _ = FIELDS.unpack(bytes(old[i] for i in positions(old, marker)))
        ssid, password = s.rstrip(b"\0").decode(), p.rstrip(b"\0").decode()
    else:
        ssid = input("Wi-Fi SSID: ")
        with warnings.catch_warnings():
            warnings.simplefilter("error", getpass.GetPassWarning)
            password = getpass.getpass("WPA2 passphrase (hidden): ")
    address = args.dns or "46.101.91.123"
    if mode == "bridge":
        address = input("DreamPi LAN IPv4 address: ").strip()
    path = DIST / MODES[mode][1]
    data = personalize(raw, offsets, ssid, password, address)
    if args.afo_server:
        for i, octet in zip(positions(raw, b"MAPLE-AFO-IP-01\0", 4), args.afo_server.packed):
            data[i] = octet
    save(path, data)
    print("Verified private firmware. Flash this file using BOOTSEL:", path)
    print("Keep it private. It contains your Wi-Fi credentials.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, EOFError, getpass.GetPassWarning) as exc:
        raise SystemExit(f"Setup failed: {exc}") from None
    except KeyboardInterrupt:
        raise SystemExit("Setup cancelled.") from None
