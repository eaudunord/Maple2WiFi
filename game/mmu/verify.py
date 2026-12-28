"""Check a 192-byte little endian _result dump against the linked SH-4 ELF."""
import struct
import subprocess
import sys
from pathlib import Path

symbols = {}
for line in subprocess.check_output(["sh-elf-nm", sys.argv[1]], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)

def check(label, actual, expected):
    if actual != expected:
        raise SystemExit(f"{label}: got {actual}, expected {expected}")

a = struct.unpack("<48I", Path(sys.argv[2]).read_bytes())
page = symbols["_page"] | 0x40000000
leaf = ".leaf" in symbols
check("magic", a[0], 0x4d325701)
check("page", a[3], page)
check("state", a[24:30], (a[1], a[2], 0x55, 1, 0x454e4421, 0x55))
reset = symbols[".leaf"] + 18 if leaf else symbols[".retstore"]
pcs = [symbols[".load"]]*2 + [symbols[".store"], symbols[".load"], reset] + [symbols[".idread"]]*2
addresses = [page, page+4] + [page+0x480]*3 + [0xc0600004, 0xc0600000]
values = [2, 16, 0, 0xffffffa5, 0, 16, 2]
for i, j in enumerate([4, 9, 14, 19, 32, 37, 42]):
    count = i + 1 + int(leaf and i >= 4)
    event = 0x60 if i in (2, 4) else 0x40
    check(f"case {i+1}", a[j:j+5], (count, addresses[i], event, pcs[i], values[i]))
print(f"PASS: {count} exceptions, control mapping, sentinel, VBR and MMUCR")
