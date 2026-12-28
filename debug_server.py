"""Receive Maple2WiFi diagnostics. Optionally serve a paired patch directory."""
import argparse
from datetime import datetime
from ipaddress import IPv4Address
from pathlib import Path
import re
import socket
import time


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", type=IPv4Address, required=True, help="This PC's LAN IPv4 address")
    parser.add_argument("--pico", type=IPv4Address, required=True, help="Accept only this Pico IP")
    parser.add_argument("--logs", type=Path, default=Path(__file__).resolve().parent / "logs")
    parser.add_argument("--patches", type=Path, help="Paired bundle directory. Omit for logging only.")
    parser.add_argument("--ota", type=Path, help="Paired firmware queue folder (requires --patches)")
    args = parser.parse_args()
    firmware = None
    if args.ota and not args.patches:
        parser.error("--ota requires --patches")
    service = None
    if args.patches:
        from patch_service import Service
        service = Service(args.patches)
        if args.ota:
            from ota_service import Firmware
            firmware = Firmware(args.ota, service.key)
            print("Paired OTA queue enabled", args.ota)
        print("Serving whitelist and patches, revision", service.revision)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((str(args.bind), 47980))
        sock.settimeout(1)
        args.logs.mkdir(parents=True, exist_ok=True)
        path = args.logs / datetime.now().strftime("Maple2WiFi-%Y%m%d-%H%M%S-%f.log")
        print(f"Listening on {args.bind}:47980 UDP for {args.pico}. Stop with Ctrl+C.")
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
                            show(f"Package {data[16:24].hex()} {'found' if response[:4]==b'PUT3' else 'unavailable'}")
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
                    show(line)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("Stopped.")
    except OSError as exc:
        raise SystemExit(f"Debug listener failed: {exc}") from None
