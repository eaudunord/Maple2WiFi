"""Generate a Maple-only payload from the verified AFO stock and patched pair."""
import hashlib
import sys
import zlib
from pathlib import Path

stock, patched = (Path(p).read_bytes() for p in sys.argv[1:])
if hashlib.sha256(stock).hexdigest() != "d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b":
    raise ValueError("Expected stock US v1.000")
if hashlib.sha256(patched).hexdigest() != "ff534101e7af0083ad980801f0e27a6a2d764c7af9e9e097801b6e02b27b9514":
    raise ValueError("Unexpected Maple build")
check = bytearray(stock)
with open("payload.h", "w", encoding="ascii") as out:
    print(f"#define GAME_SIZE {len(stock)}u", file=out)
    print(f"#define STOCK_CRC {zlib.crc32(stock)}u", file=out)
    print(f"#define RESULT_CRC {zlib.crc32(patched)}u", file=out)
    print("static void install(unsigned char *game){", file=out)
    for start, end in [(0x10c,0x10e), (0x1e4344,0x1e4350), (0x1feb64,0x1feb68), (0x2306b8,0x23164c)]:
        check[start:end] = part = patched[start:end]
        print("    { static const unsigned char bytes[] = {", file=out)
        for i in range(0,len(part),24):
            print("        "+",".join(map(str,part[i:i+24]))+",",file=out)
        print(f"    }}; memcpy(game+{start},bytes,sizeof(bytes)); }}",file=out)
    print("}", file=out)
if check != patched:
    raise ValueError("Unaccounted-for change")
