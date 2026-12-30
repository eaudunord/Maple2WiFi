"""Generate a standalone recovery copy, with no running filesystem dependency."""
import sys
from pathlib import Path

def mode_offset(data):
    marker=b"M2WMODE1"+bytes(4)
    offset=data.find(marker)
    if data.count(marker)!=1 or offset%4 or len(data)%4 or not 1024<=len(data)<=1048576:
        raise ValueError("Expected one aligned mode field in a word-aligned stage 2")
    return offset

if __name__=="__main__":
    src,out,version=sys.argv[1:]
    data=Path(src).read_bytes()
    if not 0<int(version)<=0xffffffff:
        raise ValueError("Invalid release")
    with Path(out).open("w",encoding="ascii") as f:
        f.write(f"#define BUNDLED_MODE {mode_offset(data)}u\n#define BUNDLED_RELEASE {int(version)}u\n")
        f.write("static unsigned char bundled[] __attribute__((aligned(32)))={\n")
        for i in range(0,len(data),32):
            f.write(",".join(map(str,data[i:i+32]))+",\n")
        f.write("};\n")
