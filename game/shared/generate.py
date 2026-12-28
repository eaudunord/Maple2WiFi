"""Build one relocatable Maple driver. No disc or reference executable needed."""
from pathlib import Path
import subprocess as sp
import struct, zlib
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PREFIX = sys.argv[1] if len(sys.argv) > 1 else "sh-elf-"
BASE = 0x0c010000
SLOT = 3988
SYMS = ["_dte_open", "_dte_close", "_dte_event", "_finalize", "_modem_id"]


def build(directory):
    def run(tool, *args):
        return sp.check_output([PREFIX + tool, *args], cwd=directory)

    for source in (HERE.parent / "maple.c", HERE / "probe.c"):
        run("gcc", "-m4-single-only", "-ml", "-Os", "-ffreestanding", "-fno-builtin",
            "-DM2W_SHARED", "-c", source, "-o", source.stem+".o")

    def link(start, timer, context):
        defs = dict(driver_start=start, driver_end=start+SLOT,
                    _katana_timer=timer, _maple_context=context)
        run("ld", "-m", "shlelf", *(f"--defsym={k}={v}" for k,v in defs.items()),
            "-T", HERE.parent/"link.ld", "-o", "driver.elf", "maple.o", "probe.o")
        if run("nm", "-u", "driver.elf"):
            raise ValueError("Unresolved driver symbols")
        symbols = {name:int(v,16) for v,kind,name in
                   (line.split() for line in run("nm","-n","driver.elf").decode().splitlines())}
        run("objcopy", "-O", "binary", "driver.elf", "driver.bin")
        return (directory/"driver.bin").read_bytes(), symbols

    # Vary the link address and each external symbol independently. Only
    # aligned absolute words may change. Recheck against a separate link.
    args = [BASE, 0x0c401234, 0x0c701234]
    data, syms = link(*args)
    offsets = [syms[k]-BASE for k in SYMS]
    if any(off < 0 or off%2 or off>=len(data) for off in offsets):
        raise ValueError("Invalid entry point")
    identity = syms["_modem_identity"]-BASE
    if identity < 0 or data[identity:identity+2]!=bytes([2,16]):
        raise ValueError("Missing ID bytes")
    if syms["_dma"]%32 or syms["_dma"]+1056>BASE+SLOT-31:
        raise ValueError("DMA buffer outside aligned slot")
    reloc = {}
    for kind in range(3):
        other = args.copy()
        other[kind] += 0x10000
        alt,_ = link(*other)
        check = bytearray(data)
        for pos in range(0,len(data)-3,4):
            a,b = (struct.unpack_from("<I",buf,pos)[0] for buf in (data,alt))
            if a==b:
                continue
            if pos in reloc or b-a!=0x10000 or not 0<=a-args[kind]<(SLOT if not kind else 1):
                raise ValueError("Unsupported relocation")
            reloc[pos] = (kind, a-args[kind])
            struct.pack_into("<I",check,pos,b)
        if check!=alt or not any(k==kind for k,_ in reloc.values()):
            raise ValueError("Incomplete relocation set")
    trial = [0x0c312340, 0x0c19a88e, 0x0c6247b0]
    check = bytearray(data)
    for pos,(kind,delta) in reloc.items():
        struct.pack_into("<I",check,pos,trial[kind]+delta)
    if check!=link(*trial)[0]:
        raise ValueError("Independent link mismatch")
    with Path("driver.h").open("w",encoding="ascii") as f:
        print(f"#define IDENTITY_OFFSET {identity}u",file=f)
        print("#define DRIVER_BYTES",len(data),file=f)
        print("#define DRIVER_CRC",hex(zlib.crc32(data))+"u",file=f)
        print("#ifndef M2W_STREAM",file=f)
        print("static const unsigned char driver[] = {",file=f)
        for i in range(0,len(data),24):
            print(",".join(map(str,data[i:i+24]))+",",file=f)
        print("};\n#endif\nstatic const unsigned entry[] = {"+",".join(map(str,offsets))+"};",file=f)
        print("static const struct {unsigned pos,kind,delta;} relocs[] = {",file=f)
        for pos,(kind,delta) in sorted(reloc.items()):
            print(f"    {{{pos},{kind},{delta}}},",file=f)
        print("};",file=f)
    # Pico stores wire-order, immutable replies. It never accepts an address.
    with Path("patch_frames.h").open("w",encoding="ascii") as f:
        print("static const unsigned char patch_frames[][208]={",file=f)
        for i in range(0,len(data),192):
            head=struct.pack(">I4sII",0x33e0c081,b"PS01",zlib.crc32(data),i//192)
            print("{"+",".join(map(str,head+data[i:i+192]))+"},",file=f)
        print("};",file=f)
    print(len(data),"driver bytes,",len(reloc),"relocations verified")


if __name__=="__main__":
    with tempfile.TemporaryDirectory() as d:
        build(Path(d))
