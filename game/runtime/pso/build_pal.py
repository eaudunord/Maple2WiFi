"""Build the stock PSO v2 PAL hardware trial. Run in a private build directory."""
from pathlib import Path
import argparse
import hashlib
import struct
import subprocess
import sys

SRC = Path(__file__).resolve().parent
sys.path.insert(0, str(SRC.parents[2] / "tools"))
from compat_scan import Disc

PAL_ID = bytes.fromhex("5a7ce62ffb40180b968b0baede4242ebb95df5838e183fbaab5391fcd80d43b2")
BOOT_SHA = "f1178af0a4ec1b117a8ebd620b38ea7556cb20b451951dbb3ed06c7ea7069b4a"


def verify_disc(path):
    disc = Disc(path.resolve())
    ip = disc.read(45000, 32768)
    boot = disc.get(disc.boot)
    if (hashlib.sha256(ip + boot).digest() != PAL_ID or
            hashlib.sha256(boot).hexdigest() != BOOT_SHA):
        raise ValueError("Expected stock PAL MK-5119350 V1.000 IP and 1ST_READ")
    return ip, boot


def run(*args):
    subprocess.run(args, check=True)


def build(path):
    _, boot = verify_disc(path)
    cc = ("sh-elf-gcc", "-DPSO_PAL", "-m4-single-only", "-ml", "-Os",
          "-ffreestanding", "-nostdlib", "-Wall")
    run(*cc, "-c", SRC/"driver.c", SRC/"fixture.c")
    run("sh-elf-ld", "--defsym=pal=1", "-EL", "-T", SRC/"fixture.ld",
        "driver.o", "fixture.o", "-o", "repeat.elf")
    for section, name in (("install","install"), ("aux","aux"), ("driver","repeat"),
                          ("queue","queue"), ("extra","extra"), ("test","commands")):
        run("sh-elf-objcopy", "-O", "binary", "-j", "."+section, "repeat.elf", name+".bin")
    run(*cc, "-Wl,-T,"+str(SRC/"boot.ld"), SRC/"boot.c", "-o", "boot.elf")
    run("sh-elf-objcopy", "-O", "binary", "boot.elf", "boot.mrl")
    code = Path("boot.mrl").read_bytes()
    if not 0 < len(code) <= 0x3000:
        raise ValueError("Invalid startup payload")
    header = struct.pack("<4sIII32s32s48s", b"MRL1", len(boot), len(code)+128, 0,
                         PAL_ID, hashlib.sha256(code).digest(),
                         b"PSO Ver.2 PAL - Maple BBA test")
    return header + code


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gdi", type=Path)
    args = parser.parse_args()
    data = build(args.gdi)
    Path("PSOv2PAL.m2w").write_bytes(data)
    print(len(data), hashlib.sha256(data).hexdigest())
