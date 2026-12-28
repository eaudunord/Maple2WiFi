"""Generate a private Flycast resident and a preimage manifest, never a disc."""
from pathlib import Path
import json,subprocess as sp,sys
import build as rt
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parents[1]/"tools"))
from compat_scan import Disc,sha
from library_plans import users,handoff,ginsu_dispatch,GINXFER

targets={
    "ut":(0xfe2b9b73,[
        ("1ST_READ.BIN","3bc993b6b480feebbc83d1d6c928758cd6ee0db829f552dd0eb658c02aa86c90"),
        ("UTDC.BIN","7da438734ab69aa823033da43dcada5c2f7a281f7e078d20189d7373a710adb3"),
        ("2_DP.BIN","7f299a3793459855952d8de72c28ab56184ffab976cc504e8702d676a009f65c"),
        ("2_ACC.BIN","88c1460c726ac6719e5839d0df150867fcad86e8c346e45d28d0b5e80ea3f6b7")]),
    "ps":(0x5a61014f,[
        ("1ST_READ.BIN","e819e6371948d292f666f552532d55326585cf0cbf54c5dc2963e39c53f611d9"),
        ("2_DP.BIN","0992902e1be6490ecb32d64c58a47a94560a7ec842557b9cc0ec6d50f4b8dfc1")])}

def slot_review(b,sites):
    """Inventory direct SH-4 MOV.L references. Indirect/derived addresses need tracing."""
    edits={site["offset"] for site in sites}
    for addr in (0xa0600000,0xa0600004,0xa0600008,0xa0600400,0xa0600480,0xa1001400):
        for off in rt.ptr(b,addr):
            if off%4:continue
            refs=[off-d for d in users(b,off)]
            if refs:
                yield dict(offset=off,slot=addr,readers=refs,redirected=off in edits)


def profile(b,ginsu,boot,account):
    stack=rt.stack(b)
    sites={stack:4}
    table=maple=timer=country=probe=r8=0
    if not (ginsu and boot):
        _,_,_,_,table,maple,timer,country,probe,_,_=rt.detect(b)
        rt.need(users(b,country) in ([114,102],[100,88],[204,192]),"ID readers")
        if probe:
            fn=rt.word(b,probe)-rt.base
            rt.need(users(b,probe)==[424,400] and rt.crc(b[fn:fn+52])==0xf01d1f32
                    and rt.crc(b[probe-432:probe-278])==0xeadabc46,"modem probe")
            sites[probe]=4
        sites.update({table:12,maple-5996:4,country:4})
    else:
        # Independently decoded 1ST_READ.BIN member of the US SCIF DCP.
        rt.need(b[0xb8:0xbc]==bytes.fromhex("03881189"),"stock cable check")
        rgb=b[:0xb8]+bytes.fromhex("02c8118b")+b[0xbc:]
        rt.need(sha(rgb)=="d0fcf8dff1d6729156fc10a25639d969f952ad73a664f1e15b571057a0dcdda0",
                "RGB-only bootstrap mismatch")
        sites[0xb8]=4
    if account:
        dispatch=rt.jump(b)
        rt.need(users(b,dispatch)==[56],"account launcher consumers")
        sites[dispatch]=4
        sites[rt.dreamkey(b)[0]]=12
    elif ginsu:
        dispatch=ginsu_dispatch(b)
        rt.need(dispatch is not None,"GINSU dispatch")
        r8=int(b[dispatch+3]==0x38)
        rt.need(not users(b,dispatch+40),"GINSU shared literal")
        sites.update({dispatch+4:4,dispatch+40:4})
    else:
        dispatch=rt.jump(b)
        rt.need(users(b,dispatch)==[56],"launcher consumers")
        sites[dispatch]=4
        # Only exact, dedicated slot literals may be redirected. The browser's
        # alternate driver is rejected before its first hardware access.
        reset=[(0x253978,122)] if boot else [(0x14a6ec,202),(0x31195c,122),(0x333d24,216)]
        for off,dist in reset:
            rt.need(users(b,off)==[dist] and rt.word(b,off)==0xa0600480,"slot reset")
            sites[off]=4
        if boot:
            rt.need(users(b,0x225828)==[62] and rt.word(b,0x225828)==0x8c23a2be,"disc reader")
            sites[0x225828]=4
        else:
            rt.need(users(b,0x57a38)==[132] and rt.word(b,0x57a38)==0x8c2b494e
                    and b[0x579da:0x579de]==bytes.fromhex("0b4b0900"),"MAIGO reader")
            sites[0x57a38]=4
            rt.need(b[0xdeefe:0xdef06].hex()=="16d330622822138b" and
                    b[0x150d62:0x150d6c].hex()=="29d2422f20633823048b" and
                    rt.word(b,0x150e10)==0xffff0001,"alternate adapter guards")
            for off,dist,target in [(0xdef58,90,0xa0600000),(0x333d20,222,0xa0600004),
                                    (0xdef48,106,0x8c0ef08a),(0xbd6e0,126,0x8c0ef08a),
                                    (0x104aec,198,0x8c2fc514),(0x14a704,190,0x8c160d50)]:
                rt.need(users(b,off)==[dist] and rt.word(b,off)==target,"browser trace literal")
                sites[off]=4
    row=[rt.crc(b[:256]),len(b),rt.crc(b),stack,table,maple,timer,country,probe,dispatch,r8]
    return row,[dict(offset=i,address=rt.base+i,expected=b[i:i+n].hex()) for i,n in sites.items()]

def main(kind,path):
    disc=Disc(Path(path))
    bba=kind=="ut_lan"
    ipcrc,modules=targets["ut" if bba else kind]
    ip=disc.read(45000,32768)
    rt.need(rt.crc(ip)==ipcrc and not any(ip[0x4400:0x5800]),"IP")
    ginsu=kind=="ut" or bba
    if ginsu:
        for m in ("GINXFER.BIN","PWBROWSER/GINXFER.BIN"):
            rt.need(sha(disc.get(m))==GINXFER,"GINSU")
        for m,c in (("MAIGO.BIN",0xec50ef6f),("PWBROWSER/MAIGO.BIN",0xaed9038d)):
            b=disc.get(m)
            rt.need(rt.crc(b)==c and handoff(b)["offset"]==0x362,"MAIGO")
    else:
        for m,c in (("SG_DPLDR.BIN",0x0c2470a3),("MAIGO.BIN",0x24fd9afa)):
            b=disc.get(m)
            rt.need(rt.crc(b)==c and handoff(b)["offset"]==0x362,"secondary loader")
    rows=[];manifest={}
    for m,digest in modules:
        if bba and len(rows)==2:break
        b=disc.get(m)
        rt.need(sha(b)==digest,m)
        row,sites=profile(b,ginsu,not rows,m=="2_ACC.BIN")
        if bba and m=="UTDC.BIN":
            sites=[s for s in sites if s["offset"] in (row[3],row[5]-5996)]
            rt.need(rt.word(b,row[5]+80)==0x8c2f6b74,"Maple context")
            rt.need(users(b,0xd500)==[136] and b[0xd472:0xd47e].hex()=="22d30b43090021d20b420900",
                    "Maple post-unlock callback")
            rt.need(b[0x1b8bd8:0x1b8be0].hex()=="58e0de020b42d364" and
                    b[0x1b69ca:0x1b69d0].hex()=="df5ee82e0f89","UT queue callbacks")
            for off,value in [(0x26dfe4,0x8c1c66fc),(0xd500,0x8c01ec48),(0x77e6c,0x8c08c940),(0x26dfd8,0x8c1c6548),
                    (0x26dfdc,0x8c1c666e),(0x1b67fc,0x8c1c48c8),
                    (0x1b6a60,0x8c1c48c8),(0x1b693c,0x8c1c48a0)]:
                rt.need(rt.word(b,off)==value,"DCLAN preimage")
                sites.append(dict(offset=off,address=rt.base+off,expected=b[off:off+4].hex()))
        if ginsu and m=="2_DP.BIN":
            rt.need(users(b,0x4dbc)==[186] and rt.word(b,0x4dbc)==0x8c008300
                    and b[0x4d06:0x4d0a]==bytes.fromhex("0b430900"),"PlanetWeb return")
            sites.append(dict(offset=0x4dbc,address=rt.base+0x4dbc,expected=b[0x4dbc:0x4dc0].hex()))
        row.append(rt.modem_workspace(b) if row[4] and not bba else 0)
        rows.append(row)
        review=list(slot_review(b,sites))
        if kind=="ps":
            unresolved={x["offset"] for x in review if not x["redirected"]
                        and x["slot"] in (0xa0600000,0xa0600004,0xa0600008,0xa0600480)}
            # Gameplay uses modem_id via the intervening probe literal.
            # Browser fallback is guarded by virtual country, the second probe
            # is replaced at its caller. No unreviewed direct ID/reset sites.
            guarded={0x233104,0x23310c} if m=="1ST_READ.BIN" else {
                0xdef5c,0xdef60,0x150e08,0x150e0c,0x150e14}
            rt.need(unresolved==guarded,"unreviewed slot access")
        manifest[m]=dict(sha256=digest,profile=row,sites=sites,slot_review=review)
    with open("port_profiles.h","w") as f:
        if bba:
            print("#define GINSU\n#define M2W_BBA",file=f)
        elif ginsu:
            print("#define GINSU",file=f)
            b=disc.get("2_ACC.BIN")
            ret,rings,status=rt.dreamkey(b)
            for name,value in dict(RETURN=rt.base+ret,RINGS=rt.base+rings,
                    TX=rt.word(b,rings),RX=rt.word(b,rings+12),STATUS=status).items():
                print("#define DK_"+name,hex(value),file=f)
        else:print("#define READ_SITE 0x225828\n#define READ_FN 0x8c23a2be\n"
                   "#define EXIT_READ_SITE 0x57a38\n#define EXIT_READ_FN 0x8c2b494e",file=f)
        print("#define PRIMARY_SIZE",rows[0][1],file=f)
        original=rt.word(disc.get("1ST_READ.BIN"),44)
        rt.need(original==(0x8c016aa0 if ginsu else 0x8c22eca0),"primary entry")
        print("#define PRIMARY_ENTRY",hex(original),file=f)
        print("#define GAME_PROFILE",2 if ginsu else 1,file=f)
        print("#define MAX_SIZE",max(r[1] for r in rows),file=f)
        print("static const struct Profile {U prefix,size,crc,stack,table,maple,timer,country,probe,dispatch,r8,workspace;} profiles[]={",file=f)
        for row in rows:print("{"+",".join(map(hex,row))+"},",file=f)
        print("};",file=f)
    sp.run(["sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin",
            *([] if ginsu else ["-mrelax"]),"-nostdlib","-I.","-Wl,-T,"+str(here/"runtime.ld"),here/"ports.c","-o","port.elf"],check=True)
    sp.run(["sh-elf-objcopy","-O","binary","port.elf","port.bin"],check=True)
    sy={n:int(a,16) for a,k,n in (s.split() for s in sp.check_output(
        ["sh-elf-nm","-n","port.elf"],text=True).splitlines() if s.strip())}
    manifest["symbols"]=sy
    manifest["entry"]=sy["_first"]
    manifest["primary_entry"]=original
    manifest["ip_crc"]=ipcrc
    manifest["resident_sha256"]=sha(Path("port.bin").read_bytes())
    Path("port.json").write_text(json.dumps(manifest,indent=2))
    print(kind,len(Path("port.bin").read_bytes()),hex(manifest["entry"]),hex(sy["_report"]))

if __name__=="__main__":
    main(*sys.argv[1:])
