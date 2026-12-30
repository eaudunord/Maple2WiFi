"""Build the freestanding four-packet homebrew test with the KOS SH-4 compiler."""
from pathlib import Path
import hashlib
import subprocess
import sys

src = Path(__file__).resolve().parent
out = Path(sys.argv[1])
elf = out / "probe.elf"
image = out / "probe.bin"
subprocess.run(["sh-elf-gcc", "-Os", "-ml", "-m4-single-only", "-nostdlib", "-ffreestanding",
                "-T", src / "probe.ld", src / "probe.c", out / "target-src/dcload/video.s",
                "-o", elf], check=True)
subprocess.run(["sh-elf-objcopy", "-j", ".text", "-O", "binary", elf, image], check=True)
code = image.read_bytes()
if not 0 < len(code) <= 1664:
    raise ValueError("Unexpected probe size")
image.write_bytes(code.ljust(1664, bytes(1)) + bytes((17+i*37+(i>>6)) % 256 for i in range(4096)))
print(hashlib.sha256(image.read_bytes()).hexdigest(), image)

dc = out / "target-src/dcload"
elf = out / "bulk-test.elf"
image = out / "bulk-test.bin"
subprocess.run(["sh-elf-gcc", "-Os", "-ml", "-m4-single-only", "-nostdlib", "-ffreestanding",
                "-I", dc, "-I", out / "target-inc", "-T", src / "bulk-test.ld",
                src / "bulk-test.c", dc / "video.s", dc / "maple.c", "-lgcc", "-o", elf], check=True)
subprocess.run(["sh-elf-objcopy", "-j", ".text", "-O", "binary", elf, image], check=True)
print(hashlib.sha256(image.read_bytes()).hexdigest(), image)
