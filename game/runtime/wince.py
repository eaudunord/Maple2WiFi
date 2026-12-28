"""Build verified MWP1 WinCE modem packages from local GDIs. ChatGPT 6.3 Astra."""
import argparse, json, struct, tempfile, subprocess
from pathlib import Path
from rally import u32, string, sha, Disc, need, plan

SRC=Path(__file__).resolve().parent
GAMES={
"26fd1b380981588989473e3c6ad32d6778b7f39c292d6376bf022790867fd67a":("HDR0010","Sega Rally 2 JP"),
"b15c6fac7ad832cbb92ddb89394b42bed9826b8ca4a9fa4524941e237c07cbbb":("HDR-0124","Hundred Swords"),
"639f4c65d47dab308896e9bc426afff5e7c77a6cda71d58d3149ba47996fcf1e":("T14304M","Rune Jade"),
"189719d8d3763284f74c5e66704710b9f9968118cb58aeb0a0844bd121a629ab":("T22904N","Worms World Party"),
"3c7b808ed10545bf6e85842c246ce75f17ea063ab26039f8ce000562bb0701f2":("T40209N","StarLancer"),
"4a6246a5f39bf991846050d87804b85909a79253423f02ed0a6a3222400ede09":("T40214N","Next Tetris"),
"76e49e9f4cb78c7e1bee46a2990a4ca9bcbff8e19012f2b00b29845c956c89c3":("T41903N","4x4 Evolution"),
}

def module(b,header,name):
    def pos(addr):
        i=addr-0x8c010000+2048
        need(2048<=i<len(b),"ROM offset")
        return i
    h=pos(u32(b,header))
    need(u32(b,h+8)==0x8c010000,"ROM base")
    for i in range(u32(b,h+16)):
        r=h+84+i*32
        if string(b,pos(u32(b,r+16)))!=name:continue
        e=pos(u32(b,r+20));o=pos(u32(b,r+24))
        base=u32(b,e+8)
        return dict(file=pos(u32(b,o+12)),text=base+u32(b,o+4),size=u32(b,o),
                    data=base+u32(b,o+28),capacity=u32(b,o+24),entry=base+u32(b,e+4))
    raise ValueError(name)

def profile(b):
    ident,title=GAMES[sha(b)]
    early=ident=="HDR0010"
    header=0x2408 if early else 0x844
    m=module(b,header,"maple.dll")
    s=module(b,header,"seg_rock.dll")
    mb=b[m["file"]:m["file"]+m["size"]]
    if early:
        pr,thunk=0x1730,0x3d74
        alloc=[(0x8ba,16,32),(0xb00,16,32)]
    else:
        rune=ident=="T14304M"
        pr,thunk=(0x61f8,0x68f4) if rune else (0x6964,0x7060)
        alloc=[(v+1,16,32) for v in ((0xcaa,0xf7a) if rune else (0xca2,0xf72))]
    need(mb[pr-4:pr]==bytes.fromhex("0b4001e5") and
         mb[thunk:thunk+8]==bytes.fromhex("01d002602b400900"),"Maple ABI")
    drv=s["entry"]-s["text"]+44
    need(drv==(0x39020 if early else 0x3a5a4),"WDM startup")
    conf=dict(WRITE_IAT=u32(mb,thunk+8),SUBMIT_PR=m["text"]+pr,LIST=35 if early else 34,
              CREATE_IAT=s["data"]+(0xd0 if early else 0xd8),
              COMPLETE_IAT=s["data"]+(0xc0 if early else 0xc8))
    changes={}
    for i,old,new in alloc:
        need(mb[i]==old,"DMA allocation and release")
        changes[m["file"]+i]=bytes([new])
    return title,m,s,conf,changes,s["file"]+drv

def build(d):
    need(d.boot=="0WINCEOS.BIN","Expected CE boot")
    ip=d.read(45000,32768);b=d.get(d.boot)
    need(sha(b) in GAMES and d.product==GAMES[sha(b)][0],"Unsupported CE image")
    if d.product=="HDR0010":plan(d)
    title,m,s,conf,changes,drv=profile(b)
    code=s["text"]+0x2000
    data=s["data"]+0x10000
    with tempfile.TemporaryDirectory() as folder:
        w=Path(folder)
        (w/"ce_profile.h").write_text("".join(f"#define {k} {v:#x}\n" for k,v in conf.items()))
        (w/"ce.ld").write_text(f"""ENTRY(_driver_entry)
SECTIONS {{
 . = {code};
 .text : {{ *(.text*) *(.rodata*) }}
 .data : {{ *(.data*) }}
 . = {data};
 .bss : {{ _start_bss = .; *(.bss*) *(COMMON) _end_bss = .; }}
}}""")
        def run(*cmd):return subprocess.check_output(cmd,cwd=w,text=True)
        run("sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin",
            "-nostdlib","-I.","-Wl,-T,ce.ld",SRC/"ce_wdm.c",SRC/"ce_calls.S","-o","ce.elf")
        run("sh-elf-objcopy","-O","binary","ce.elf","ce.bin")
        sy={k:int(v,16) for v,_,k in (a.split() for a in run("sh-elf-nm","ce.elf").splitlines())}
        payload=(w/"ce.bin").read_bytes()
    need(len(payload)<0x6000 and sy["_end_bss"]<=s["data"]+s["capacity"],"driver bounds")
    changes[s["file"]+0x2000]=payload
    changes[drv]=struct.pack("<I",sy["_driver_entry"])
    out=bytearray(b);records=bytearray();end=2048;sites=[]
    for offset,value in sorted(changes.items()):
        need(end<=offset and offset+len(value)<=len(b),"overlap")
        end=offset+len(value)
        records+=struct.pack("<II",offset,len(value))+value
        sites.append([offset,len(value),sha(b[offset:end])])
        out[offset:end]=value
    source=sha(ip+b)
    header=struct.pack("<4sIII32s32s48s",b"MWP1",len(b),128+len(records),len(changes),
            bytes.fromhex(source),bytes.fromhex(sha(out)),(title+" - WinCE modem 01").encode())
    return header+records,dict(title=title,source=source,stock=sha(b),patched=sha(out),maple=m,
        modem=s,abi=conf,symbols=sy,sites=sites)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("gdi",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--manifest",type=Path)
    a=p.parse_args()
    need(a.output.suffix.lower()==".m2w" and (not a.manifest or a.manifest.suffix==".json"),"output extension")
    pkg,manifest=build(Disc(a.gdi.resolve()))
    a.output.write_bytes(pkg)
    if a.manifest:a.manifest.write_text(json.dumps(manifest,indent=2))
    print(manifest["title"],manifest["source"][:12],len(pkg),sha(pkg))
