"""Build exact-image MWP1 trials for Sega SDK startup variants."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import sys
import argparse
from reload import HERE, Disc, sha, need, APP, BASE, rt

# Offsets are relative to the first byte of the executable.
OUTTRIGGER_US = "566adfd5c2415db6b062ae8b2e8875a654057bc38d5d8212c3f81b0de5a78fc8"
NT = {
    OUTTRIGGER_US:
        ("Outtrigger US - BBA", 0x50, 0x2800, 0x0c010000, 0x0c847bec,
         0x371d8, 0x3c868, 0x164440, 0x166a00, 0x118ea8, [0x118ed4]),
    "976425811959babd0a9447d6078366243054956921c5ae67418a37af4c67053c":
        ("Culdcept II JP - BBA", 0x34, 0x1000, APP, 0x8c392138,
         0x43b08, 0x67560, 0x47e48, 0x4a438, 0x1257d8, [0xe83dc,0xe88f0,0x11440c]),
}


def compile_stage(tmp, flags, source):
    def run(*cmd):
        return subprocess.check_output(cmd, cwd=tmp)
    cc = ["sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding",
          "-nostdlib","-fno-builtin","-fno-common","-I."]
    if "DIRECT_IMAGE" in flags:
        cc.append("-Wl,--defsym,local_image=1")
    defs = [f"-D{k}={v:#x}" for k,v in flags.items()]
    sources=[HERE/source]
    if "NT_BROWSER" in flags:
        sources.append(HERE/"nt_lan.c")
    run(*cc,*defs,"-Wl,-T,"+str(HERE/"legacy.ld"),*sources,"-o","resident.elf")
    run("sh-elf-objcopy","-O","binary","resident.elf","resident.bin")
    code = (tmp/"resident.bin").read_bytes()
    code += bytes(-len(code)%4)
    sy = {name:int(a,16) for a,kind,name in (line.split() for line in
          run("sh-elf-nm","resident.elf").decode().splitlines())}
    if "F355_WEB" in flags:
        need(sy["_web_start"]==BASE and sy["_limit"]<=BASE+0x2800,"F355 web extent")
        return code,sy
    if "DIRECT_IMAGE" in flags:
        need(0x8c014000<=sy["_first"]<0x8c014000+len(code)<=0x8c018000,"Image bounds")
        return code,sy
    need(BASE <= sy["_first"] < BASE+len(code) <= BASE+16384, "Resident bounds")
    run(*cc, "-c",f"-DSTUB={flags['STUB']:#x}",f"-DFIRST={sy['_first']:#x}",
        f"-DWORDS={len(code)//4}",HERE/"legacy.S","-o","stage.o")
    run("sh-elf-objcopy","-O","binary","-j",".text","stage.o","stage.bin")
    stub = (tmp/"stage.bin").read_bytes()
    need(len(stub)==96,"Unexpected copy stub length")
    return stub+code,sy


def package(disc,b,label,writes,sy):
    out = bytearray(b)
    runs = bytearray()
    end = 0
    for off,chunk in sorted(writes.items()):
        need(off>=end and off+len(chunk)<=len(b) and chunk,"Invalid write range")
        end = off+len(chunk)
        runs += struct.pack("<II",off,len(chunk))+chunk
        out[off:end] = chunk
    identity = hashlib.sha256(disc.read(45000,32768)+b).digest()
    need(len(runs)+128<=32768 and len(label)<48,"Package too large")
    blob = struct.pack("<4sIII32s32s48s",b"MWP1",len(b),len(runs)+128,len(writes),
                       identity,hashlib.sha256(out).digest(),label.encode())+runs
    return blob,dict(symbols=sy,sha256=sha(b),source=identity.hex(),label=label)


# These games use normal DTE callbacks but a different Maple list builder.
MODEMS = {
    "bf4d89d5ad20db276bd58c24e9f7c6b874d53b18ae000aaed75845fe3ace6a20":
        ("F355 Challenge US",0x50,0x2200,0x0c010000,0x0c2dcf90,
         0x10d4f6,0xdc678,0xdeac0,0x130264,0x213d1713,
         {0xa9710:"modem_identity",0xaa1b8:"reset_latch",0xaa1d0:"other_probe",
          0x115494:"reset_latch",0x115790:"modem_identity"}),
    "1d52416210e1d6238f9226ff589e9e93381b6b693bc8611a4d2306dfc5f80690":
        ("Golf Shiyouyo 2 JP",0x34,0x17d200,APP,0x8c27a00c,
         0x5d496,0x270b0,0x296a0,0xf9cf8,0x06b2bc15,
         {0x2a5ac:"modem_id",0x69c3c:"reset_latch",0x6a088:"modem_identity",
          0x14fcd0:"modem_identity",0x15c078:"reset_latch",0x15c090:"other_probe"}),
}


def modem(disc,b,profile):
    import reload
    from reload_modem import render_modem
    label,field,pad,origin,ctx,start,eol,final,read,web_crc,probes=profile
    table=start+114
    tick=rt.word(b,start+418)
    need(rt.word(b,eol)==origin+final and
         struct.unpack_from("<III",b,table)==tuple(origin+start+i for i in (0,330,450)) and
         rt.crc(b[tick-origin:tick-origin+32])==0x33036e9e,"Unexpected DTE")
    fix={**probes,table:"opened",table+4:"dte_close",table+8:"dte_event",eol:"final",read:"after_read"}
    net=dict(kind="events",timer=tick,context=ctx,workspace=rt.modem_workspace(b,origin))
    if origin!=APP:
        # Keep the game driver local until the final browser transfer.
        del fix[read]
        rows=[dict(size=len(b),entry=rt.word(b,field),reader=0,sites=[
            dict(offset=i,value=v,edit=False) for i,v in sorted(fix.items())],
            network=net,prefix=rt.crc(b[:256]),crc=rt.crc(b))]
        flags=dict(FIELD=field,RELOAD_MODEM=1,ALTERNATE_ENTRY=1,DIRECT_IMAGE=1,F355_GAME=1)
        with tempfile.TemporaryDirectory() as tmp:
            tmp=Path(tmp)
            (tmp/"bindings.h").write_text(render_modem(rows))
            (tmp/"reload_plan.h").write_text(reload.render(dict(rows=rows,loaders=[])))
            code,sy=compile_stage(tmp,flags,"reload.c")
        need(rt.word(b,0xcf318)==0x8c008300 and not any(b[0x4000:0xa800]),"F355 staging")
        # Home Page reads into LOW and calls the saved destination after
        # shutdown. Do not replace the destination of the disc read.
        need(rt.word(b,0x130270)==0x8c008300 and rt.word(b,0x13026c)==0x0c021200
             and b[0x130236:0x130242].hex()=="0dd30b430900f1520b420900",
             "Unexpected F355 Home Page transfer")
        fix[0x13026c]="web_shutdown"
        fix[0xcf318]="launch_web"
        installed={i:sy["_"+v] for i,v in fix.items()}
        installed[field]=sy["_first"]
        return browser_package(disc,b,label,field,0x8000,None,web_crc,installed,None,
                               dict(F355_WEB=1),(code,sy))
    return browser_package(disc,b,label,field,pad,read,web_crc,fix,net,{})


def browser_package(disc,b,label,field,pad,read,web_crc,fix,net,extra,local=None):
    import reload
    from reload_modem import recognize,render_modem,reset_pair,slot_literals
    web=disc.get("2_DP.BIN")
    need(rt.crc(web)==web_crc,"Browser changed")
    browser,sites=recognize(web,True)
    loader,_,kinds,fn=reload.launcher_sites(web,False,True,True)
    need(not set(sites).intersection(loader),"Conflicting browser edits")
    def row(name,data,entry,reader,edits,network):
        patches=[dict(offset=i,before=data[i:i+4].hex(),value=v,edit=False) for i,v in sorted(edits.items())]
        return dict(name=name,size=len(data),entry=entry,reader=reader,sites=patches,network=network,
                    prefix=rt.crc(data[:256]),crc=rt.crc(data),sha256=sha(data))
    rows=[row(disc.boot,b,rt.word(b,field),rt.word(b,read) if read else 0,fix,net),
          row("2_DP.BIN",web,rt.word(web,44),fn,{**sites,**loader},browser)]
    if local:
        driver,driver_sy=local
        need(driver_sy["_limit"]<=APP+0x8000,"Game driver bounds")
        rows[0]["sites"].append(dict(offset=0x4000,before=b[0x4000:0x4000+len(driver)].hex(),
                                      value=driver.hex(),edit=True))
        rows[0]["sites"].sort(key=lambda s:s["offset"])
    loaders=[]
    for name in ("MAIGO.BIN","SG_DPLDR.BIN"):
        raw=disc.get(name)
        need(len(raw)==14856 and reload.handoff(raw)["offset"]==0x362 and
             reset_pair(raw,0x704) and slot_literals(raw)=={0x704,0x708},"Unexpected loader")
        loaders.append(rt.crc(raw))
    flags=dict(FIELD=field,STUB=(APP+pad)|0x20000000,RELOAD_MODEM=1,ALTERNATE_ENTRY=1,**extra)
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp)
        (tmp/"bindings.h").write_text(render_modem(rows))
        (tmp/"reload_plan.h").write_text(reload.render(dict(rows=rows,loaders=loaders)))
        code,sy=compile_stage(tmp,flags,"reload.c")
    need(not any(b[pad:pad+len(code)]) and not pad%32,"No staging space")
    writes={pad:code,field:struct.pack("<I",flags["STUB"])}
    if local:
        writes.update({i:struct.pack("<I",v) for i,v in fix.items()})
        writes[0x4000]=driver
    blob,m=package(disc,b,label,writes,sy)
    if local:
        m.update(game=driver_sy)
    m.update(rows=rows,field=field,pad=pad,span=16384)
    reload.verify_plan(disc,m)
    return blob,m


def direct_package(disc,b,label,field,code,sy,targets):
    need(len(b)>=0x8000 and not any(b[0x4000:0x8000]),"Occupied program area")
    writes={0x4000:code,field:struct.pack("<I",sy["_first"])}
    writes.update({off:struct.pack("<I",sy["_"+name]) for off,name in targets.items()})
    blob,m=package(disc,b,label,writes,sy)
    m.update(field=field,pad=0x4000,targets=targets,direct=True)
    return blob,m


def build(disc):
    b = disc.get(disc.boot)
    digest = sha(b)
    if digest in MODEMS:
        return modem(disc,b,MODEMS[digest])
    need(digest in NT, "Unsupported primary")
    label,field,pad,origin,ctx,provider,hw,eol,final,status,checks = NT[digest]
    def word(off):
        return rt.word(b,off)
    cb = word(hw+0x110)
    need(word(hw+0x114)==cb+4 and word(eol)==origin+final,"Callback layout")
    table = provider+0x1c4
    flags = dict(PRIMARY_ENTRY=word(field),STUB=(APP+pad)|0x20000000,FIELD=field,
                 MAPLE_CTX=ctx,CB_ADDR=cb,NT_LAN=1)
    targets = {table:"start",table+16:"send_frame",table+20:"stop",table+24:"mac",
               status:"link_ready",eol:"final",**{off:"query" for off in checks}}
    if digest == OUTTRIGGER_US:
        # Only the Discover state loads this literal. Request and renewal
        # use separate references to the original ntLan retry setting.
        need(word(0x101426)==0x1f13e103 and word(0x118470)==0x0c6cf258 and
             b[0x118388:0x118390]==bytes.fromhex("39 d2 3a d3 22 61 12 2d") and
             b[0x11846e:0x118470]==b"\xb8\x0b","Unexpected DHCP Discover loop")
        flags["OUTTRIGGER_DHCP"]=1
        targets[0x118470]="discover_attempts"
    for i,delta in enumerate((0,0x132,0x150,0x192,0x1b4,0x9e,0x32e)):
        need(word(table+i*4)==origin+hw+delta,"ntLan provider changed")
    need(word(status)==origin+hw+0xdde,"Unexpected link check")
    if origin==APP:
        need(word(0x82e0)==0x8c008300 and word(0x1138c4)==0x8c008300,
             "Unexpected game/browser handoff")
        # The normal Home Page menu uses a separate read-and-call path.
        need(word(0x1138b0)==0x8c0155ee and word(0x113884)==0x0009410b,
             "Unexpected Culdcept browser reader")
        targets.update({eol:"nt_final",0x82e0:"low_jump",0x1138b0:"after_read"})
        extra=dict(MAPLE_CTX=ctx,CB_ADDR=cb,NT_LAN=1,NT_BROWSER=1)
        return browser_package(disc,b,label,field,pad,0x1138b0,0x614173e6,targets,None,extra)
    flags["DIRECT_IMAGE"]=1
    with tempfile.TemporaryDirectory() as tmp:
        code, sy = compile_stage(Path(tmp),flags,"nt_lan.c")
    blob,m=direct_package(disc,b,label,field,code,sy,targets)
    m.update(provider=origin+provider,ctx=ctx)
    return blob,m


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("gdi",type=Path)
    ap.add_argument("output",type=Path)
    args=ap.parse_args()
    need(args.output.suffix.lower()==".m2w","Expected .m2w")
    payload,_=build(Disc(args.gdi.resolve()))
    args.output.write_bytes(payload)
