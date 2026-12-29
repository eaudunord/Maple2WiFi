"""Build the US Visual Concepts VCModem trials against verified disc images."""
import argparse
import struct
from pathlib import Path
import tempfile
import reload
from reload import Disc, need, sha, rt
import legacy

# Layouts have the same service ABI, with different retail ring structures.
PROFILES={
    "4b949225eedb2aa3ef6f3b1e3bae40a3ecb143f1e5c0a404b07fe39d5c7904b1":
        ("Ooga Booga US",0x0c2136e8,0x0c162c4c,0x0c125640,0,0),
    "f67c07f2a6f9983d669a6726f79832420b0ca01f96d9d00858c8280b9eea43d7":
        ("NBA 2K2 US",0x0c7a2fe8,0x0c7053e4,0x0c23d820,0x2123a0,0x4ae6c),
    "57a1e8d35ba2ffec22ea1942207c333cb0d3cfcac69420bc2cbad5f5d55e7f99":
        ("NFL 2K2 US",0x0c8593c8,0x0c782a84,0x0c2227c0,0x127420,0x68c98),
}


def row(name,b,sites,entry):
    edits=[dict(offset=i,before=b[i:i+4].hex(),value=v,edit=False) for i,v in sorted(sites.items())]
    return dict(name=name,size=len(b),prefix=rt.crc(b[:256]),crc=rt.crc(b),
                entry=entry,reader=0,sites=edits,sha256=sha(b),network=None,kinds=["VCModem"])


def build(disc):
    boot=disc.get(disc.boot)
    sports="MAIN.BIN" in disc.files
    name="MAIN.BIN" if sports else disc.boot
    b=disc.get(name)
    label,modem,result,service,tx,serial=PROFILES[sha(b)]
    need(bool(tx)==sports and rt.word(b,0x1fcac)==0xc031e60 and
         rt.word(b,8)==0xc020000, "Unexpected VCModem version")
    flags=dict(VC_BASE=modem,VC_RESULT=result,VC_ADD=service)
    rows=[]
    sites={0x1fcac:"vc_final"}
    if sports:
        need(sha(boot)=="0024d74d1bb1fdc1e535d85ea90e5a57ff4e0b86f3c6e67aa95049f59d07cb6f"
             and sha(disc.get("GINSUX.BIN"))==reload.GINXFER,"Unexpected sports launcher")
        launch,_,kinds,_=reload.launcher_sites(boot,True,False)
        need(kinds==["GINSU"],"Missing GINSU transfer")
        rows.append(row(disc.boot,boot,launch,rt.word(boot,44)))
        flags["MAX_SECTORS"]=(len(b)+2047)//2048
        hooks={tx+delta:fn for delta,fn in (
            (0,"idle"),(0xe0,"idle"),(0x1c0,"service"),(0x400,"dial"),(0x580,"init"),
            (0x680,"shutdown"),(0x900,"hangup"),(0xa40,"byte"),(0xae0,"read"),
            (0xba0,"write"),(0x660,"idle"),(0x860,"idle"))}
        sites[serial]="vc_idle"
    else:
        flags.update(VC_OOGA=1,FIELD=8,STUB=0xac022000,ALTERNATE_ENTRY=1)
        hooks={0xf7840:"idle",0xf7960:"write",0xf7a20:"idle",0xf7b20:"read",
               0xf7c00:"service",0xf7dc0:"dial",0xf7f40:"init",0xf82e0:"hangup",
               0x105a80:"idle",0x105b80:"idle"}
    for off,fn in hooks.items():
        need(off%4==0 and off+12<=len(b),"Invalid VCModem hook")
        sites.update({off:0x402bd001,off+4:0x00090009,off+8:"vc_"+fn})
    rows.append(row(name,b,sites,rt.word(b,8)))
    m=dict(rows=rows,loaders=[],source=sha(disc.read(45000,32768)+boot),vc=flags)
    if sports:
        blob=reload.compile_plan(m,label)
    else:
        pad=0x12000
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp)
            (tmp/"reload_plan.h").write_text(reload.render(m))
            code,sy=legacy.compile_stage(tmp,flags,"reload.c")
        need(not any(boot[pad:pad+len(code)]),"Occupied Ooga Booga stage")
        blob,_=legacy.package(disc,boot,label,{pad:code,8:struct.pack("<I",flags["STUB"])},sy)
        m.update(symbols=sy,span=16384,pad=pad,field=8)
    reload.verify_plan(disc,m)
    return blob,m


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("gdi",type=Path)
    ap.add_argument("output",type=Path)
    args=ap.parse_args()
    need(args.output.suffix.lower()==".m2w","Expected .m2w")
    blob,_=build(Disc(args.gdi.resolve()))
    args.output.write_bytes(blob)
