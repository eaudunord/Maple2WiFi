"""Private Power Smash Flycast RAM trial. The optional CLI builds a private low-memory bundle."""
import json, hashlib, struct, subprocess, tempfile
from pathlib import Path
import flycast_trials as ft

BASE, LIMIT = 0x8c004000, 0x8c008000
SRC = Path(__file__).resolve().parent


def build(directory):
    directory = Path(directory).resolve()
    m = json.loads((directory/"port.json").read_text())
    with tempfile.TemporaryDirectory() as work:
        d = Path(work)
        subprocess.run(["sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin",
                        *([] if "UTDC.BIN" in m else ["-mrelax"]),"-nostdlib","-I",str(directory),"-I",str(SRC),
                        "-DM2W_LOW_RAM","-Wl,--defsym,m2w_low=1,-T,"+str(SRC/"runtime.ld"),str(SRC/"ports.c"),"-o","trial.elf"],cwd=d,check=True)
        subprocess.run(["sh-elf-objcopy","-O","binary","trial.elf","trial.bin"],cwd=d,check=True)
        sy = subprocess.check_output(["sh-elf-nm","-n","trial.elf"],cwd=d,text=True)
        m["symbols"] = {n:int(a,16) for a,k,n in (line.split() for line in sy.splitlines())}
        m["entry"] = m["symbols"]["_first"]
        sections = subprocess.check_output(["sh-elf-size","-A","trial.elf"],cwd=d,text=True)
        _,size,start = next(l.split() for l in sections.splitlines() if l.startswith(".bss "))
        return m,(d/"trial.bin").read_bytes(),int(start)+int(size)


def run(g,go,until,directory):
    m,code,end = build(directory)
    assert BASE < m["entry"] < BASE+len(code) <= end <= LIMIT
    go(.75)
    assert LIMIT <= g.pc() < 0x8c010000
    game,web = "1ST_READ.BIN","2_DP.BIN"
    primary = m[game]
    assert hashlib.sha256(g.read(0x8c010000,primary["profile"][1])).hexdigest()==primary["sha256"]
    before = g.read(BASE,LIMIT-BASE)
    print("preboot distinct bytes",len(set(before)),"first byte",hex(before[0]),"end",hex(end),flush=True)
    guard = hashlib.shake_256(b"maple-low-test").digest(LIMIT-end)
    ft.send(g,BASE,code.ljust(end-BASE,bytes(1))+guard)
    ft.send(g,0x8c01002c,struct.pack("<I",m["entry"]))
    def verify(module):
        row = m[module]["profile"]
        stock = int.from_bytes(g.read(0x8c010000+row[3],4),"little")
        tail = g.read(end,len(guard))
        textlen = m["symbols"]["_report"]-BASE
        changes = [hex(end+i) for i,(x,y) in enumerate(zip(guard,tail)) if x!=y]
        print(module,"stock floor",hex(stock),"changed guard",len(changes),changes[:4],
              "polls",ft.report(g,m)[4],flush=True)
        assert stock==0x8c00c000 and not changes and g.read(BASE,textlen)==code[:textlen]
        ft.ps_slot_check(g,m,module)
    go(18)
    verify(game)
    for to_web in (True,False):
        ft.ps_switch(g,go,until,m,to_web)
        verify(web if to_web else game)
    print("Low resident round trip passed",flush=True)


if __name__=="__main__":
    import sys
    sys.path.insert(0,str(SRC.parents[1]/"tools"))
    from compat_scan import Disc
    m,code,end=build(sys.argv[1])
    disc=Disc(Path(sys.argv[2]))
    ip=disc.read(45000,32768)
    app=disc.get("1ST_READ.BIN")
    import zlib
    if (zlib.crc32(ip)!=m["ip_crc"] or hashlib.sha256(app).hexdigest()!=m["1ST_READ.BIN"]["sha256"]
        or not BASE<=m["entry"]<BASE+len(code)<=end<=LIMIT):
        raise ValueError("Resident or disc mismatch")
    label=sys.argv[4].encode("ascii")
    if not 1<=len(label)<=47:raise ValueError("Label length")
    data=struct.pack("<4sIII32s32s48s",b"MRL1",len(app),128+len(code),m["entry"]-BASE,
                     hashlib.sha256(ip+app).digest(),hashlib.sha256(code).digest(),label)
    dest=Path(sys.argv[3])
    if dest.suffix.lower()!=".m2w":raise ValueError("Expected .m2w output")
    dest.write_bytes(data+code)
