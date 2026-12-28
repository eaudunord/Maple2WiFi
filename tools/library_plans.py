"""Read a compatibility manifest. Generate offline candidates, never a whitelist."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib
from compat_scan import Disc, sha

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from game.runtime import build as runtime

KEYS="match crc simulated_crc base table finalizer probe country model block start timer context".split()
LAUNCHER="823f58ab9b914226a99226263357883de4e0e2cd4daac0c750cd5c0382a6b7c7"
GINXFER="fa12196993a7c757a78565963e257cd33443f80b3f226729fdc1cf7da51ed5b3"


def ginsu_dispatch(b):
    # The two known compilers use different preserved registers for the entry.
    hits=[i for i in runtime.allof(b,bytes.fromhex("e3522c"))
          if i>=6 and i%4==0 and i+52<=len(b) and
          zlib.crc32(b[i-6:i+52]) in (0x57626fa3,0x4b9f5628) and not users(b,i+40)]
    return hits[0] if len(hits)==1 else None


def users(data,addr):
    return [addr-i for i in range(max(0,addr-1024),addr,2)
            if data[i+1]>>4==13 and ((i+4)&~3)+4*data[i]==addr]


def handoff(data):
    # Last MOV.L loads the entry-pointer address, then dereferences and
    # jumps through R0 with a NOP delay slot. Both literals have earlier users.
    if len(data)!=14856:
        return None
    hits=[]
    for i in runtime.ptr(data,0x8c00e004):
        if (i>=0x128 and i%4==0 and runtime.word(data,i-12)==0x8c010000
                and users(data,i)==[254,198] and users(data,i-12)==[240,202]
                and zlib.crc32(data[i-0x128:i+4])==0x741aff67):
            hits.append(i-198)
    if len(hits)!=1:
        return None
    at=hits[0]
    return dict(offset=at,expected=data[at:at+10].hex(),entry_pointer=0x8c00e004)


def browser_sites(data):
    """Locate the ChuChu-style browser contract independently of title or region."""
    _,_,_,stack,table,final,timer,country,probe,jump,reader=runtime.detect(data)
    epilogue,rings,status=runtime.dreamkey(data)
    base=runtime.base
    word=lambda i:runtime.word(data,i)
    start=word(table)-base
    tick=word(timer)-base
    if not (start>=0 and table==start+142 and timer==start+510 and
            word(table+4)==base+start+384 and word(table+8)==base+start+538 and
            zlib.crc32(data[start:start+110])==0xc8d627c7 and
            zlib.crc32(data[start+384:start+430])==0x6a1a2f10 and
            tick%2==0 and zlib.crc32(data[tick:tick+32])==0x33036e9e and
            not probe and not runtime.ptr(data,0xa0600004) and
            runtime.ptr(data,0xa0600000)==[country] and users(data,country)==[204,192] and
            zlib.crc32(data[country-204:country-180])==0x62cdfbb7):
        raise ValueError("browser DTE or identity")
    exit_ptr=runtime.one((i for i in runtime.ptr(data,0x8c0000e0)
        if i>=138 and i%4==0 and word(i-8)==0x8c008000 and word(i-4)==0x8c000064
        and users(data,i)==[86] and zlib.crc32(data[i-138:i-72])==0x73b9c644),"exit")
    sites={"stack":(stack,4),"table":(table,12),"eol":(final-5996,4),
           "identity":(country,4),"connect":(epilogue,12),"exit":(exit_ptr,4)}
    spans=sorted((i,i+n) for i,n in sites.values())
    if any(i%4 or i<0 or end>len(data) for i,end in spans) or any(
            end>next_i for (_,end),(next_i,_) in zip(spans,spans[1:])):
        raise ValueError("browser site bounds")
    return dict(base=base,timer=word(timer),context=word(final+80),rings=base+rings,
                tx=word(rings),rx=word(rings+12),status=status,jump=jump,reader=reader,
                sites={key:dict(offset=i,address=base+i,expected=data[i:i+n].hex())
                       for key,(i,n) in sites.items()})


def probe(proc, data):
    if not 0<len(data)<=6*1024*1024:
        return {"skip":"outside loader bounds"}
    proc.stdin.write(struct.pack("<I",len(data))+data)
    proc.stdin.flush()
    values=[int(x,16) for x in proc.stdout.readline().split()]
    if len(values)!=len(KEYS) or values[1]!=zlib.crc32(data):
        raise ValueError("scanner protocol or CRC mismatch")
    result=dict(zip(KEYS,values))
    if not result["match"] and values[1]!=values[2]:
        raise ValueError("unexpected change to rejected module")
    return result


def modules(disc, job):
    targets={name.upper():role for name,role in job["modules"].items()}
    if disc.boot in disc.files:
        targets.setdefault(disc.boot,"Boot")
    for name in disc.files:
        leaf=name.split("/")[-1]
        if leaf in ("2_DP.BIN","2_ACC.BIN","MAIGO.BIN"):
            targets.setdefault(name,"Return candidate" if leaf=="MAIGO.BIN" else "Browser")
        if leaf=="GINXFER.BIN":
            targets.setdefault(name,"GINSU")
        if leaf in ("SG_DPLDR.BIN","WC_DPLDR.BIN"):
            targets.setdefault(name,"Launcher")
    return targets


def analyze(data,proc):
    plan=probe(proc,data)
    result=dict(sha256=sha(data),size=len(data),katana=plan)
    if result["sha256"]==GINXFER:
        result["ginsu_transfer"]=8192
    dispatch=ginsu_dispatch(data)
    if dispatch is not None:
        result["ginsu_dispatch"]=dispatch
    transfer=handoff(data)
    if transfer:
        result["handoff"]=transfer
    for field,fn in (("overlay",runtime.detect),("carrier",runtime.dreamkey)):
        try:
            result[field]=fn(data)
        except (ValueError,struct.error,IndexError) as exc:
            result[field+"_missing"]=str(exc).split(":")[0]
    if "overlay" in result and "carrier" in result:
        try:
            result["browser_plan"]=browser_sites(data)
        except (ValueError,struct.error,IndexError) as exc:
            result["browser_missing"]=str(exc)
    if plan.get("match"):
        plan["expected"]={key:data[plan[key]:plan[key]+n].hex() for key,n in
            (("table",12),("country",4),("model",4),("probe",4),("finalizer",4)) if plan[key]}
        plan["slot_sha256"]=sha(data[plan["block"]:plan["block"]+3988])
    return result


def inventory(jobs,proc,prior):
    cache={}
    rows=[]
    for job in jobs:
        disc=Disc(Path(job["source"]))
        targets=modules(disc,job)
        launchers=[m for m in targets if targets[m]=="Launcher"]
        known=bool(launchers) and all(sha(disc.get(m))==LAUNCHER for m in launchers)
        for name,role in targets.items():
            data=disc.get(name)
            digest=sha(data)
            key=(job["title"],name)
            if key in prior and digest!=prior[key]:
                raise ValueError("Changed baseline: "+str(key))
            if digest not in cache:
                cache[digest]=analyze(data,proc)
            rows.append(dict(title=job["title"],product=disc.product,revision=disc.revision,
                             disc=disc.disc_id,role=role,module=name,boot=name==disc.boot,
                             family=job["family"],prior=key in prior,known_launcher=known,
                             **cache[digest]))
    missing=set(prior)-{(r["title"],r["module"]) for r in rows}
    if missing:
        raise ValueError("Missing prior modules: "+str(missing))
    return rows


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("manifest",type=Path)
    ap.add_argument("output",type=Path)
    ap.add_argument("--prior",type=Path)
    ap.add_argument("--probe",nargs="+",required=True)
    args=ap.parse_args()
    prior={}
    if args.prior:
        prior={(r["title"],r["module"]):r["sha256"] for r in json.loads(args.prior.read_text("utf8"))}
    with subprocess.Popen(args.probe,stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        rows=inventory(json.loads(args.manifest.read_text("utf8")),proc,prior)
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("probe failed")
    args.output.write_text(json.dumps(rows,indent=2,ensure_ascii=False)+"\n","utf8")
    args.output.with_suffix(".md").write_text(report(rows),"utf8")
    print(len(rows),"modules,",len({r["sha256"] for r in rows}),"distinct")


def report(rows):
    lines=["# Maple2WiFi library survey","",
           "Static checks on locally supplied images. No runtime support is granted by these results.",
           "The accompanying JSON contains full hashes, file offsets, preimages and simulated CRCs.",
           "A dash means no separate module was identified in the inspected files.",
           "Handoff counts include browser launchers, return candidates and GINSU files. Presence does not prove execution.",
           "", "| Disc | Gameplay or service | Browser candidate | Handoffs |",
           "|---|---|---|---|"]
    def label(r):
        k=r["katana"].get("match")
        if "browser_plan" in r:
            name="DreamKey site plan"
        elif k:
            name="Current layout" if k==1 else "Cached probe trial"
        elif r["role"]=="Browser":
            name="Overlay leads" if "overlay" in r else "Trace transport"
        elif r["role"]=="WinCE OS":
            name="WinCE serial driver"
        elif r["family"]=="Sports":
            name="Trace VCModem"
        elif r["family"]=="PSO":
            name="Trace PSO module"
        elif "overlay" in r:
            name="Overlay leads"
        else:
            name="Trace transport"
        return f"{r['module']} · {name} · {r['sha256'][:10]}"
    for title in dict.fromkeys(r["title"] for r in rows):
        group=[r for r in rows if r["title"]==title]
        def column(roles):
            return "<br>".join(label(r) for r in group if r["role"] in roles) or "—"
        play=column(("Game","WinCE OS","WinCE service","PSO module","KDDI","KDDI lobby"))
        web=column(("Browser",))
        transfer=[r for r in group if r["role"] in ("Launcher","Return candidate","GINSU")]
        count=sum("handoff" in r or "ginsu_transfer" in r for r in transfer)
        lines.append(f"| {title} | {play} | {web} | {count}/{len(transfer)} |")
    return "\n".join(lines)+"\n"


if __name__=="__main__":
    main()
