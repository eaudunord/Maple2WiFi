"""Provision the Pico's encrypted service banks from the temporary setup AP."""
import argparse
import getpass
import hmac
import http.client
import os
import struct
from ipaddress import IPv4Address
from pathlib import Path

from setup_sd import vpn_files


def service_data(pair, host, debug=None, ota=False, vpn=None, afo="146.185.135.179"):
    if len(pair) != 32 or not any(pair):
        raise ValueError("Expected a nonzero 32-byte patch.key")

    def address(value):
        ip = IPv4Address(value)
        if not 0 < ip.packed[0] < 224 or ip.is_loopback:
            raise ValueError("Expected a unicast IPv4 address")
        return ip.packed

    profiles = list(vpn_files(vpn, pair).values()) if vpn else []
    sizes = [len(p) for p in profiles] + [0] * (8 - len(profiles))
    return struct.pack("<8s4B4s4s32s4s8I", b"M2WSVC01", bool(debug), 1, bool(ota),
                       len(profiles), address(debug) if debug else bytes(4),
                       address(host), pair, address(afo), *sizes) + b"".join(profiles)


def messages(data, password, pin):
    from cryptography.hazmat.primitives.ciphers.aead import AESGCM
    if len(password) != 14 or len(pin) not in (4, 8) or not pin.isdigit():
        raise ValueError("Read the 14-character KEY and 4-digit PIN from the Pico")
    cipher = AESGCM(hmac.digest(password.encode("ascii"), pin.encode("ascii"), "sha256"))
    for offset in range(0, len(data), 448):
        header = struct.pack("<II", offset, len(data))
        iv = os.urandom(12)
        block = cipher.encrypt(iv, data[offset:offset+448], header)
        yield b"svc=" + (header + iv + block).hex().encode("ascii")


def transfer(data, password, pin):
    for i, body in enumerate(messages(data, password, pin), 1):
        conn = http.client.HTTPConnection("192.168.4.1", 80, timeout=8)
        try:
            conn.request("POST", "/", body, {"Content-Type": "application/x-www-form-urlencoded",
                                              "Connection": "close"})
            response = conn.getresponse()
            last = i * 448 >= len(data)
            expected = b"M2W-STAGED" if last else b"M2W-NEXT"
            if response.status != 200 or not response.read(8192).endswith(expected):
                raise ValueError("Upload refused. Check the OLED code, setup AP and card removal.")
            print(f"\rSending settings {min(i*448, len(data))}/{len(data)}", end="", flush=True)
        finally:
            conn.close()
    print("\nStaged. Wait for SETTINGS SAVED on the OLED and automatic restart.")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--pair", required=True, type=Path, help="Local patch.key file")
    ap.add_argument("--patch-host", required=True, type=IPv4Address, help="Patch server IPv4 on the home LAN")
    ap.add_argument("--debug-host", type=IPv4Address, help="Optional LAN telemetry receiver")
    ap.add_argument("--ota", action="store_true", help="Enable paired firmware updates")
    ap.add_argument("--vpn", type=Path, help="Authorized folder of .conf files and server.list")
    ap.add_argument("--afo", default="146.185.135.179", type=IPv4Address)
    args = ap.parse_args()
    try:
        data = service_data(args.pair.read_bytes(), args.patch_host, args.debug_host,
                            args.ota, args.vpn, args.afo)
        print("Replace onboard services. Omitted VPN, OTA and debug options will be disabled.")
        print("Remove the card with power off. Boot into setup Wi-Fi and join M2W-XXXX.")
        password = getpass.getpass("OLED KEY: ").strip().upper()
        pin = getpass.getpass("OLED CODE: ").strip()
        transfer(data, password, pin)
    except ImportError:
        ap.error("Install the Python cryptography package")
    except (ValueError, OSError, http.client.HTTPException) as exc:
        ap.error(str(exc))


if __name__ == "__main__":
    main()
