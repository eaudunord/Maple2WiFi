"""Receive Maple2WiFi diagnostics and optionally host a public HTTP source."""
import argparse
import hashlib
from datetime import datetime
from ipaddress import IPv4Address
from pathlib import Path
import re
import socket
import time


def package_offer(packet, data):
    """Fingerprint the immutable GET3 snapshot, even if the file is replaced."""
    disc = packet[16:24].hex()
    if data is None:
        return f"Package {disc} unavailable"
    digest = hashlib.sha256(data).hexdigest()
    label = "".join(chr(c) if 32 <= c <= 126 else "?"
                    for c in data[80:128].split(b"\0", 1)[0])
    return (f"Package {disc} found build={digest[:12]} bytes={len(data)} "
            f"sha256={digest} stage=offered name={label}")


def patch_line(line, offered=None):
    """Never promote an offer, preview or cached download to a running game."""
    if not line.startswith("PATCH_BUILD "):
        return line
    fields, sep, name = line.partition(" name=")
    match = re.fullmatch(
        r"PATCH_BUILD disc=([0-9a-f]{16}) sha256=([0-9a-f]{64}|unknown) "
        r"source=(server|sd|flash) stage=(preview|transfer|session|idle) session=(\d+)", fields)
    if not match or not sep:
        return line
    disc, digest, source, stage, session = match.groups()
    check = "uncompared"
    if offered and offered[16:24].hex() == disc and digest != "unknown":
        check = "same" if hashlib.sha256(offered).hexdigest() == digest else "different"
    return (f"PATCH_BUILD build={digest[:12]} disc={disc} source={source} "
            f"stage={stage} session={session} last_offer={check} sha256={digest} name={name}")


def browser_trace(line):
    """Decode the reserved state-3 PS01 sample from the Power Smash browser."""
    if not line.startswith("PS_DTE module=2 ") or " state=3 " not in line:
        return line
    try:
        fields = dict(item.split("=", 1) for item in line.split()[1:])
        ticks, flags, drivers, detect, dial, probe, source, copy = (
            int(fields[k]) for k in ("ticks", "submit", "seq", "tx", "rx", "closes", "get", "put"))
        if ticks >> 8 != 0xd9:
            return line
        def result(bit, value):
            if flags & (bit << 1):
                return str(value if value < 128 else value - 256)
            return "entered" if flags & bit else "unseen"
        return (f"PS_BROWSER polls={fields['polls']} opens={fields['opens']} "
                f"detected={ticks & 255} selected={drivers & 255} "
                f"detect_rc={result(1, detect)} dial_arg={drivers >> 8 if flags & 4 else 'unseen'} "
                f"dial_rc={result(4, dial)} probe_rc={result(16, probe)} "
                f"factory={int(bool(flags & 64))} factory_hook={flags >> 7 & 1} "
                f"table_hook={source} copy_hook={copy}")
    except (KeyError, ValueError):
        return line


def decode(data):
    if not data.startswith(b"M2W1 seq=") or len(data) > 1152 or not data.endswith(b"\n"):
        return None
    if not re.fullmatch(rb"[ -~\n]+", data):
        return None
    lines = data.decode("ascii").splitlines()
    match = re.fullmatch(r"M2W1 seq=([0-9]{1,10}) ms=[0-9]+(?: [a-z0-9]+=[0-9]+)+", lines[0])
    if match:
        return int(match[1]), [browser_trace(line) for line in lines]


def encode_redirects(raw):
    import struct
    if len(raw)>4096 or not raw.endswith(b"\n"):
        raise ValueError("incomplete or oversized redirect list")
    rows = {}
    for line in raw.decode("ascii").splitlines():
        fields = line.partition("#")[0].split()
        if not fields:
            continue
        if len(fields) not in (3,4):
            raise ValueError("invalid redirect record")
        src, dst = map(IPv4Address, fields[:2])
        port = int(fields[2])
        proto = {"tcp":6,"udp":17}.get(fields[3].lower() if len(fields)==4 else "tcp")
        if (not proto or not 1<=port<=65535 or src==dst or
            any(a.is_multicast or a.is_loopback or a.is_link_local or a.is_unspecified or
                a.is_reserved for a in (src,dst)) or
            (not dst.is_global and str(dst)!="10.200.0.1")):
            raise ValueError("invalid redirect endpoint")
        key = src,port,proto
        if key in rows:
            raise ValueError("duplicate redirect")
        rows[key] = struct.pack("!4s4sHB",src.packed,dst.packed,port,proto)
    if not 1<=len(rows)<=24:
        raise ValueError("invalid redirect count")
    return b"".join(rows.values())


class RedirectFeed:
    """Refresh independently of patch delivery. Keep the last validated list."""
    data = b""
    def __init__(self, root, online=True):
        import threading
        self.cache = root / "dnat-cache.txt"
        try:
            self.data = encode_redirects(self.cache.read_bytes())
        except (OSError,ValueError):
            pass
        if online:
            threading.Thread(target=self.refresh,daemon=True).start()

    def refresh(self):
        import urllib.request
        import http.client
        url = "https://shumania.ddns.net/dnat.txt"
        while True:
            try:
                with urllib.request.urlopen(url,timeout=8) as reply:
                    if reply.status!=200 or reply.url!=url:
                        raise ValueError("unexpected redirect source")
                    raw = reply.read(4097)
                    if reply.length:
                        raise ValueError("short redirect list")
                data = encode_redirects(raw)
                if data!=self.data:
                    tmp = self.cache.with_suffix(".tmp")
                    tmp.write_bytes(raw)
                    tmp.replace(self.cache)
                    self.data = data
                print("DreamPi redirects ready",len(data)//11,flush=True)
            except (OSError,ValueError,EOFError,http.client.HTTPException) as exc:
                print("Keeping cached or built-in DreamPi redirects",exc,flush=True)
            time.sleep(21600 if self.data else 300)

    def reply(self, query, key):
        import hmac
        data = self.data
        if len(query)!=12 or not query.startswith(b"RUL1") or not data:
            return None
        body = b"RSP1"+query[4:]+data
        return body+hmac.digest(key,body,"sha256")


def main(port=47980):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", type=IPv4Address, required=True, help="This PC's LAN IPv4 address")
    parser.add_argument("--pico", type=IPv4Address, required=True, help="Accept only this Pico IP")
    parser.add_argument("--logs", type=Path, default=Path(__file__).resolve().parent / "logs")
    parser.add_argument("--patches", type=Path, help="Paired bundle directory. Omit for logging only.")
    parser.add_argument("--package-dir", type=Path, help="Use this folder for .m2w files only (requires --patches)")
    parser.add_argument("--ota", type=Path, help="Paired firmware queue folder (requires --patches)")
    parser.add_argument("--http-site", type=Path, help="Public source directory exported by patch_http.py")
    parser.add_argument("--http-port", type=int, default=8080)
    args = parser.parse_args()
    if args.http_site and not args.http_site.is_dir():
        parser.error("--http-site must be an existing directory")
    firmware = None
    if args.ota and not args.patches:
        parser.error("--ota requires --patches")
    if args.package_dir and (not args.patches or not args.package_dir.is_dir()):
        parser.error("--package-dir requires --patches and an existing folder")
    service = None
    if args.patches:
        from patch_service import Service
        service = Service(args.patches, args.package_dir)
        redirects = RedirectFeed(args.patches, not args.bind.is_loopback)
        if args.ota:
            from ota_service import Firmware
            firmware = Firmware(args.ota, service.key)
            print("Paired OTA queue enabled", args.ota)
        print("Serving whitelist and patches, revision", service.revision)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((str(args.bind), port))
        sock.settimeout(1)
        if args.http_site:
            from patch_http import Files, ThreadingHTTPServer
            from threading import Thread
            http = ThreadingHTTPServer((str(args.bind), args.http_port), Files)
            http.site = args.http_site.resolve()
            http.pico = str(args.pico)
            Thread(target=http.serve_forever, daemon=True).start()
            print(f"HTTP source http://{args.bind}:{http.server_port}/ for {args.pico}")
        args.logs.mkdir(parents=True, exist_ok=True)
        path = args.logs / datetime.now().strftime("Maple2WiFi-%Y%m%d-%H%M%S-%f.log")
        print(f"Listening on {args.bind}:{sock.getsockname()[1]} UDP for {args.pico}. Stop with Ctrl+C.")
        print("Log file", path)
        print("Expect a status line every two seconds once Wi-Fi connects.", flush=True)
        last = time.monotonic()
        previous = None
        warned = False
        with path.open("x", encoding="utf-8", buffering=1) as log:
            def show(line):
                line = datetime.now().isoformat(timespec="milliseconds") + "  " + line
                print(line, flush=True)
                print(line, file=log)
            if service:
                show("PACKAGE_SET mode=" + ("override" if args.package_dir else "paired"))
            while True:
                if not warned and time.monotonic() - last > 7:
                    show("No recent debug packets. Check Pico power, IP addresses and Windows firewall.")
                    warned = True
                try:
                    data, sender = sock.recvfrom(65535)
                except socket.timeout:
                    continue
                if sender[0] != str(args.pico):
                    continue
                if service and data.startswith(b"RUL1"):
                    response = redirects.reply(data,service.key)
                    if response:
                        sock.sendto(response,sender)
                    continue
                if firmware and data.startswith(b"MFW1"):
                    try:
                        response = firmware.reply(data, show)
                        if response:
                            sock.sendto(response, sender)
                    except (OSError, ValueError) as exc:
                        show(f"OTA error {exc}")
                    continue
                if service and data.startswith((b"GET1", b"GET2", b"GET3")):
                    response = service.reply(data)
                    if response:
                        sock.sendto(response, sender)
                        if data.startswith(b"GET3") and data[12:16]==bytes(4):
                            show(package_offer(data, service.package if response[:4]==b'PUT3' else None))
                        if data[12:] == bytes(4):
                            show(f"Serving patch bundle revision {service.revision}")
                    continue
                message = decode(data)
                if not message:
                    continue
                seq, lines = message
                if previous is not None and seq != previous + 1:
                    show(f"Sequence changed {previous} -> {seq} (loss, reordering or reboot)")
                previous = seq
                last = time.monotonic()
                warned = False
                for line in lines:
                    show(patch_line(line, getattr(service, "package", None)))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("Stopped.")
    except OSError as exc:
        raise SystemExit(f"Debug listener failed: {exc}") from None
