"""Build the stock PSO v2 hardware trial. Run in a private build directory."""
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


REGIONS = {
    "PAL": (PAL_ID, BOOT_SHA),
    "US": (bytes.fromhex("e41800b25f72e969cfa3b9f0c22f4061a72488b169f6010b17f951621a4facb1"), BOOT_SHA),
    "JP": (bytes.fromhex("da2086bd486e3d23481424e421270f04f0736958469012fc34e7b7e6375bcead"),
           "0581c3eb42610a962141165a94da5d7a7a58e271f371944368472195cc9b5b48"),
}


def verify_disc(path, region="PAL"):
    identity, digest = REGIONS[region]
    disc = Disc(path.resolve())
    ip = disc.read(45000, 32768)
    boot = disc.get(disc.boot)
    if (hashlib.sha256(ip + boot).digest() != identity or
            hashlib.sha256(boot).hexdigest() != digest):
        raise ValueError(f"Expected stock PSO Ver. 2 {region} IP and 1ST_READ")
    return ip, boot


def run(*args):
    subprocess.run(args, check=True)


def build(path, region="PAL"):
    _, boot = verify_disc(path, region)
    cc = ("sh-elf-gcc", f"-DPSO_{region}", "-m4-single-only", "-ml", "-Os",
          "-ffreestanding", "-nostdlib", "-Wall")
    run(*cc, "-c", SRC/"driver.c", SRC/"fixture.c")
    run("sh-elf-ld", f"--defsym={region.lower()}=1", "-EL", "-T", SRC/"fixture.ld",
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
                         REGIONS[region][0], hashlib.sha256(code).digest(),
                         f"PSO Ver.2 {region} - Maple BBA RX2".encode())
    return header + code


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gdi", type=Path)
    parser.add_argument("--region", choices=REGIONS, default="PAL")
    args = parser.parse_args()
    data = build(args.gdi, args.region)
    Path(f"PSOv2{args.region}.m2w").write_bytes(data)
    print(len(data), hashlib.sha256(data).hexdigest())
