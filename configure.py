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
               b"MAPLE-DIRECT-01\0", "e08fa89e5e5fad014b5c19e8b8af1cd824e4cb5a64af8457b3e4ddefd76c0b48"),
    "bridge": ("maple_net-template.uf2", "PRIVATE-Pico2W.uf2",
               b"MAPLE-NET-CFG01\0", "d3ce1c5e3261b1d74d0b56d05b4de633784b2222a0b1828c5999c2751ec10acf"),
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


LAN_MARKER = b"MAPLE-LAN-CFG01\0"
LAN = struct.Struct("B4s4s4s")


def lan_settings(args):
    network = args.network
    if not network:
        print("1. Static IP + manual port forwarding or router DMZ")
        print("2. DHCP + UPnP (request UDP 7980 only during Alien Front Online)")
        print("3. DHCP without UPnP (original behaviour)")
        choice = input("Direct networking [3]: ").strip()
        network = {"1": "static", "2": "upnp", "3": "dhcp", "": "dhcp"}.get(choice)
        if not network:
            raise ValueError("Choose 1, 2 or 3")
    if network != "static":
        if any(v is not None for v in (args.ip, args.gateway, args.netmask)):
            raise ValueError("--ip, --gateway and --netmask require static networking")
        return LAN.pack(2 if network == "upnp" else 0, b"", b"", b"")

    print("Use an unused address outside the DHCP pool. Disconnect any DreamPi session using it.")
    print("Set forwarding on the router yourself. Prefer a game-specific rule over DMZ.")
    gateway = ipaddress.IPv4Address(args.gateway or input("Router LAN IPv4 address: ").strip())
    mask = args.netmask
    if not mask and not args.gateway:
        mask = input("Subnet mask [255.255.255.0]: ").strip()
    mask = mask or "255.255.255.0"
    subnet = ipaddress.IPv4Network(f"{gateway}/{mask}", strict=False)
    suggestion = ipaddress.IPv4Address((int(gateway) & ~255) | 98)

    def usable(ip):
        return (ip in subnet and ip not in (subnet.network_address, subnet.broadcast_address)
                and not (ip.is_multicast or ip.is_loopback or ip.is_reserved or ip.is_unspecified
                         or ip.is_link_local) and ip.packed[0] != 0)

    if not usable(gateway):
        raise ValueError("Invalid router address or mask")
    default = str(suggestion) if usable(suggestion) and suggestion != gateway else ""
    prompt = f"Pico LAN IPv4 [{default}]: " if default else "Pico LAN IPv4: "
    ip = ipaddress.IPv4Address(args.ip or (default if args.gateway else input(prompt).strip() or default))
    if ip == gateway or not usable(ip):
        raise ValueError("Choose a different host address on the router's subnet")
    print("Direct mode will use", ip, "with manual router rules.")
    return LAN.pack(1, ip.packed, subnet.netmask.packed, gateway.packed)


def set_lan(data, settings):
    indexes = positions(data, LAN_MARKER, LAN.size)
    if any(data[i] for i in indexes):
        raise ValueError("Network settings already populated")
    for i, byte in zip(indexes, settings):
        data[i] = byte
    if bytes(data[i] for i in indexes) != settings:
        raise ValueError("LAN settings verification failed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", nargs="?", choices=MODES)
    parser.add_argument("--network", choices=("static", "upnp", "dhcp"), help="Direct Wi-Fi address and forwarding mode")
    parser.add_argument("--gateway", help="Static mode router IPv4 address")
    parser.add_argument("--ip", help="Static mode Pico IPv4 address")
    parser.add_argument("--netmask", help="Static subnet mask or prefix length")
    parser.add_argument("--afo-server", type=ipaddress.IPv4Address, help="Override Alien Front Online server IPv4 address")
    parser.add_argument("--debug-host", type=ipaddress.IPv4Address, help="Send diagnostics to this LAN PC on UDP 47980")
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
    if mode == "bridge" and any(v is not None for v in (args.network, args.ip, args.gateway, args.netmask)):
        parser.error("DreamPi handles forwarding in bridge mode. Use a separate DHCP lease for the Pico.")
    host = args.debug_host
    if host and (host.is_multicast or host.is_loopback or host.is_reserved
                 or host.packed[0] == 0):
        parser.error("--debug-host requires a LAN unicast address")
    raw, offsets = prepare(mode, args.template)
    if mode == "direct":
        settings = lan_settings(args)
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
    if mode == "direct":
        set_lan(data, settings)
    if args.afo_server:
        for i, octet in zip(positions(raw, b"MAPLE-AFO-IP-01\0", 4), args.afo_server.packed):
            data[i] = octet
    if host:
        for i, octet in zip(positions(raw, b"MAPLE-DEBUG-01\0\0", 4), host.packed):
            data[i] = octet
        path = path.with_name(f"PRIVATE-{mode.title()}-Debug.uf2")
        print("LAN debug enabled for", host, "UDP 47980. Peer addresses will be visible.")
    save(path, data)
    print("Verified private firmware. Flash this file using BOOTSEL:", path)
    print("Keep it private. It contains your Wi-Fi credentials.")


if __name__ == "__main__":
    try:
        import sys
        if sys.argv[1:2] == ["sd"]:
            import setup_sd
            del sys.argv[1]
            setup_sd.main()
        else:
            main()
    except (OSError, ValueError, EOFError, getpass.GetPassWarning) as exc:
        raise SystemExit(f"Setup failed: {exc}") from None
    except KeyboardInterrupt:
        raise SystemExit("Setup cancelled.") from None
