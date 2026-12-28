from pathlib import Path
import sys,struct,hashlib,zlib,subprocess as sp
if "--dsp-probe" in sys.argv and "--bench" not in sys.argv:
    raise ValueError("DSP probe is emulator-only")
if "--at-trace" in sys.argv:sys.argv.append("--telemetry")
here=Path(__file__).resolve().parent
def call(*args):sp.run(args,check=True)
call("sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin","-c",*(["-DDSP_WINDOW"] if "--dsp-window" in sys.argv else []),*(["-DDSP_PROBE"] if "--dsp-probe" in sys.argv else []),*(["-DAT_TRACE"] if "--at-trace" in sys.argv else []),*(["-DTELEMETRY"] if "--telemetry" in sys.argv else []),*(["-DMONITOR"] if "--monitor" in sys.argv or "--telemetry" in sys.argv else []),*(["-DSTAGES"] if "--stages" in sys.argv else []),*(["-DBENCH"] if "--bench" in sys.argv else []),here/"reg.c",here/"vector.S")
call("sh-elf-ld","-m","shlelf","-T",here/"registers.ld","-o","reg.elf","vector.o","reg.o")
call("sh-elf-objcopy","-O","binary","reg.elf","driver.bin")
s=sp.check_output(["sh-elf-nm","-n","reg.elf"]).decode()
Path("symbols").write_text(s)
sy={n:int(a,16) for a,k,n in (l.split() for l in s.splitlines())}
stock=Path(sys.argv[1]).read_bytes()
if hashlib.sha256(stock).hexdigest()!="d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b": raise ValueError("Expected stock AFO US v1.000")
x=bytearray(stock)
edits={0x1e446c:sy['_begin'],0x21021c:sy['_setup'],0x20f804:sy['_modemstart'],0x20c1cc:sy['_boot'],0x20cf34:sy['_boot'],0x210054:sy['_boot'],0x1feb64:sy['_tick'],0x1eaa84:sy['_probe'],0x1fb598:sy['_identity'],0x1fb148:0xcc008480,0x1fb320:0xcc008400,0x1e4460:sy['_setup'],0x1e4470:sy['_timer'],0x1e448c:sy['_closemodem']}
edits[0x1c4]=sy["_dialfmt"]
if "--monitor" in sys.argv or "--telemetry" in sys.argv:
    for offset in (0x1fd3bc,0x1fd9a8):edits[offset]=sy["_watch_get"]
    for offset in (0x1fce00,0x1fd890):edits[offset]=sy["_watch_put"]
if "--dsp-window" in sys.argv:
    # Two aligned, non-PC-relative prologues. vector.S replays all six
    # original instructions before jumping to the first untouched one.
    for offset,name,prologue in [
        (0x1f940c,"_dsp_read","e62f5360d62fc62f224ff87f"),
        (0x1f9520,"_dsp_write","e62fd62fc62fb62fa62f224f"),
    ]:
        if stock[offset:offset+12]!=bytes.fromhex(prologue):
            raise ValueError("Unexpected DSP entry")
        edits[offset]=0x412bd101  # mov.l @(1,pc),r1 / jmp @r1
        edits[offset+4]=0x00090009
        edits[offset+8]=sy[name]
drv=Path('driver.bin').read_bytes()
if "--dsp-window" in sys.argv:
    for off,entry in [(0x1f940c,"_raw_read"),(0x1f9520,"_raw_write")]:
        start=sy[entry]-sy["_vectors"]
        if drv[start:start+12]!=stock[off:off+12]:
            raise ValueError("DSP trampoline must preserve displaced instructions")
if any(drv[:0x100]+drv[0x10c:0x400]+drv[0x478:0x600]):
    raise ValueError("Vector padding changed")
with open("payload.h","w") as f:
 print("#define GAME_SIZE",len(x),file=f)
 print("#define STOCK_CRC",hex(zlib.crc32(stock)),file=f)
 print("static void install(unsigned char *game){",file=f)
 for o,v in edits.items():
    struct.pack_into('<I',x,o,v)
    print(f"*(uint32_t *)(game+{o})={hex(v)};",file=f)
 print("}\n#define RESULT_CRC",hex(zlib.crc32(x)),file=f)
 print("static const unsigned char code[]={",file=f)
 packed=drv[0x100:0x10c]+drv[0x400:0x478]+drv[0x600:]
 for i in range(0,len(packed),24):print(",".join(map(str,packed[i:i+24]))+",",file=f)
 print("};",file=f)
protected = [(0x1e42d2, 0x1e4340), (0x1e4344, 0x1e4350),
             (0x1e441c, 0x1e445a), (0x1e4494, 0x1e4516),
             (0x2306b8, 0x23164c)]
if any(x[a:b] != stock[a:b] for a, b in protected):
    raise ValueError("Native DTE or modem block changed")
if sy["_vectors"]!=0x8c008800 or len(drv)>0x3000:
    raise ValueError("Window layout")
Path("reg.ram").write_bytes(x)
call(sys.executable,here.parent/'live/loader.py')
p=Path('kos-src/loader.c')
s=p.read_text().replace("Live MMU 01","Telemetry 05" if "--telemetry" in sys.argv else "Monitor 04" if "--monitor" in sys.argv else "Stages 03" if "--stages" in sys.argv else "Registers 02").replace("    source=(uintptr_t)image", """    memset(image+0x400,0,0x3400);
    memcpy(image+0x900,code,12);
    memcpy(image+0xc00,code+12,120);
    memcpy(image+0xe00,code+132,sizeof code-132);
    source=(uintptr_t)image""")
if "verified. Launching AFO" not in s or "memcpy(image+0xe00" not in s:
    raise ValueError("Unexpected loader template")
if "--telemetry" in sys.argv:
    # Fit the original menu extent without changing any validation checks.
    for old,new in [
        ("Select stock AFO with the drive button.", "Select AFO."),
        ("Checking stock game and applying driver...", "Checking AFO..."),
        ("Reset to return to the menu.", "Reset to exit."),
        ("Wrong disc. Use MK-51171 US v1.000.", "Wrong disc."),
        ("Cannot open stock 1ST_READ.BIN.", "Check 1ST_READ.BIN"),
        ("Wrong revision or already patched.", "Need stock AFO."),
        ("Not enough staging memory.", "Out of RAM."),
        ("Telemetry 05 verified. Launching AFO...", "Telemetry 05 verified."),
        ("Reading game disc...", "Reading..."),
    ]:
        s=s.replace(old,new)
if "--at-trace" in sys.argv:s=s.replace("Telemetry 05","AT Trace 06")
if "--dsp-window" in sys.argv:s=s.replace("AT Trace 06","DSP Window 07")
p.write_text(s)
call("cmake","-G","Ninja","-S","kos-src","-B","kosbuild","-DCMAKE_TOOLCHAIN_FILE="+str(Path(sys.argv[2]).resolve()))
call("cmake","--build","kosbuild")
print(len(drv),hex(sy['_trace']))
