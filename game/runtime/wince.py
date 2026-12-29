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
    if not early:
        # The Maple worker tests the completion bit, processes controller
        # replies, sets R9 on success and acknowledges interrupt 18.
        ack=pr+42
        literal=((ack+4)&~3)+4*mb[ack]
        stub=u32(mb,literal)-m["text"]
        need(mb[pr+20:pr+28]==bytes.fromhex("f4521d9338220589") and
             mb[pr+30:ack]==bytes.fromhex("0b40836401e901a0090000e9") and
             mb[ack+1:ack+6]==bytes.fromhex("d00b4012e4") and
             stub==(0x684c if rune else 0x6fb8) and
             mb[stub:stub+8]==bytes.fromhex("01d002602b400900") and
             u32(mb,stub+8)==m["data"]+0x64,"Maple completion ABI")
        conf.update(ACK_IAT=u32(mb,stub+8),ACK_PR=m["text"]+ack+6)
    changes={}
    for i,old,new in alloc:
        need(mb[i]==old,"DMA allocation and release")
        changes[m["file"]+i]=bytes([new])
    return title,m,s,conf,changes,s["file"]+drv

# File offsets and replacements verified against the supplied server disc.
# Fixed LBAs let the hook reject unrelated reads before touching their buffers.
RUNE_JADE = (
    ("WINCE/RUNE.EXE",343467,0x1510a8,b"146.185.135.179\0",
     "934a5969f8fe9487d15ee5d4f3ae909e9beb9845d977d06d5df2287290d7d48f",
     "ab7d23857441a4a28a7e3dcc17531681737f56473f979487ac3fda2aa107e06d"),
    ("WINCE/IWLOBBYENGINE.DLL",343407,0x17c78,bytes.fromhex("0b0000e0"),
     "409b0f562efbd93a688d184eb9016ac56ade401075b32b7254e4dc64fe239411",
     "22fb806824bb98b152c7afe34db93eaee66a380271eb005323e2fe98609a4021"),
)
HUNDRED_SWORDS = (
    ("GAMESETTING.DLL",433935,0xbb4a8,b"146.185.135.179\0",
     "9e04b9619446b657ef66044ec217a11cbdfd44ee54e33d837c251704e841ac19",
     "2f69a1a2ee10350380a7ff5a9da37709b9a10edcbbe3eb253cc46c28da04c00f"),
    ("IWLOBBYENGINE.DLL",433875,0x17cac,bytes.fromhex("0b0000e0"),
     "8f3ac2a72d60b7a5e74da327ae9be6c9cae1cbf0291655242b939e36a8bbc400",
     "959bca6b4c2d74336385b3b5ff65a856835791816b0ca59c75c0ede4c6ec6e2c"),
)


def disc_edits(d,rules):
    edits=[]
    for name,start,off,patch,stock,updated in rules:
        data=d.get(name)
        need(d.files[name]==(start,len(data)) and sha(data)==stock,
             "Build from the stock disc: "+name)
        need(0<len(patch)<=16 and off>=0 and off+24<=len(data) and
             off%2048+24<=2048,"Unsupported disc edit")
        need(sha(data[:off]+patch+data[off+len(patch):])==updated,
             "Server patch mismatch: "+name)
        edits.append((start+off//2048,off%2048,data[off:off+24],patch))
    return edits


def install_disc_hook(w,run,os,modem,changes,edits):
    cd=module(os,0x844,"wsegacd.dll")
    site=cd["file"]
    worker={
        "0f073dac81c36fc087084e994953ae963a1d1edb2430351568995df32865150c":0xe24,
        "5aedb92d176f58317a1c5bb53e77513013caa7062a2b14132a0b9eb7a3460b9f":0xdec,
    }.get(sha(os[site:site+cd["size"]]))
    need(worker and os[site+worker:site+worker+6]==bytes.fromhex("40e0fe033518"),
         "Unverified WSEGACD worker")
    # Keep the filter in the CD driver's own mapped text. WDEVICE maps
    # the modem DLL before the game loads its networking modules. Never
    # branch into the kernel's P1 alias from a WinCE driver thread.
    gate=cd["text"]+0x200
    pos=modem["file"]+0x5000
    address=modem["text"]+0x5000
    sectors=[e[0] for e in edits]
    def array(data):
        return "{"+",".join(map(str,data))+"}"
    rows=["{%d,%d,%d,%s,%s}"%(lba,offset,len(new),array(old),array(new))
          for lba,offset,old,new in edits]
    (w/"disc_rules.h").write_text("static const Edit edits[]={"+",".join(rows)+"};")
    (w/"disc.ld").write_text(f"""ENTRY(_on_read)
SECTIONS {{
 _sector_lo = {min(sectors)};
 _sector_hi = {max(sectors)};
 .gate {gate} : {{ *(.gate) }}
 . = {address};
 .text : {{ *(.text*) *(.rodata*) }}
 .data : {{ *(.data*) }}
 .bss : {{ *(.bss*) *(COMMON) }}
 ASSERT(_on_read == {gate}, "disc entry")
 ASSERT(SIZEOF(.data) + SIZEOF(.bss) == 0, "disc state")
}}""")
    run("sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin",
        "-nostdlib","-I.","-Wl,-T,disc.ld",SRC/"ce_disc.S",SRC/"ce_disc.c","-o","disc.elf")
    run("sh-elf-objcopy","-O","binary","-j",".text","disc.elf","disc.bin")
    payload=(w/"disc.bin").read_bytes()
    need(0<len(payload)<=4096 and modem["size"]>=0x6000,"disc hook bounds")
    run("sh-elf-objcopy","-O","binary","-j",".gate","disc.elf","gate.bin")
    code=(w/"gate.bin").read_bytes()
    # Shorten the high-density mount debug message to an empty UTF-16
    # string. The next string begins at +0x240. No section sizes change.
    need(0<len(code)<=64 and os[site+0x1fc:site+0x200]==bytes.fromhex("5c004300"),"CD gate bounds")
    changes[site+0x1fc]=bytes(4)+code
    # BSR, delay NOP, NOP. The original release loop is untouched.
    disp=(gate-(cd["text"]+worker+4))//2
    need(-2048<=disp<=2047,"CD gate out of reach")
    changes[site+worker]=struct.pack("<3H",0xb000|(disp&4095),9,9)
    changes[pos]=payload


def build(d,wide_rx=False,*,dcnet=False):
    need(d.boot=="0WINCEOS.BIN","Expected CE boot")
    ip=d.read(45000,32768);b=d.get(d.boot)
    need(sha(b) in GAMES and d.product==GAMES[sha(b)][0],"Unsupported CE image")
    if d.product=="HDR0010":plan(d)
    title,m,s,conf,changes,drv=profile(b)
    if wide_rx:
        need(d.product=="T41903N" and "ACK_IAT" in conf,"224-byte test requires 4x4 Evolution US")
        conf["CE_RX6"]=1
    rules={"HDR-0124":HUNDRED_SWORDS,"T14304M":RUNE_JADE}
    edits=[] if dcnet else disc_edits(d,rules.get(d.product,()))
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
        if edits:install_disc_hook(w,run,b,s,changes,edits)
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
    label=title+(" - modem 03 + server" if edits else " - WinCE modem 02")
    if d.product=="HDR-0124" and edits and "ACK_IAT" in conf:
        label=title+" - modem 04 + server"
    if dcnet and d.product in rules:label=title+" - DCNet modem"
    if wide_rx:label=title+" - WinCE RX224"
    header=struct.pack("<4sIII32s32s48s",b"MWP1",len(b),128+len(records),len(changes),
            bytes.fromhex(source),bytes.fromhex(sha(out)),label.encode())
    return header+records,dict(title=title,source=source,stock=sha(b),patched=sha(out),maple=m,
        modem=s,abi=conf,symbols=sy,sites=sites)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("gdi",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--manifest",type=Path)
    p.add_argument("--wide-rx",action="store_true",help="Experimental 224-byte replies for 4x4 Evolution US")
    p.add_argument("--dcnet",action="store_true",help="Keep original server addresses and lobby library")
    a=p.parse_args()
    need(a.output.suffix.lower()==".m2w" and (not a.manifest or a.manifest.suffix==".json"),"output extension")
    pkg,manifest=build(Disc(a.gdi.resolve()),a.wide_rx,dcnet=a.dcnet)
    a.output.write_bytes(pkg)
    if a.manifest:a.manifest.write_text(json.dumps(manifest,indent=2))
    print(manifest["title"],manifest["source"][:12],len(pkg),sha(pkg))
