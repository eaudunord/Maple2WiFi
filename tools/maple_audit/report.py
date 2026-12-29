"""Join a catalog screen with paired stock Flycast CSV logs. Offline only."""
import argparse
from collections import Counter
import csv
import hashlib
from html import escape
import json
from pathlib import Path
import re

DELAYS=(0,250,1000,1800,3300,4400,6000,8000,0)
CYCLES_PER_US=200

def parse(path,control=False):
    with path.open(encoding="utf-8",newline="") as fp:
        rows=list(csv.DictReader(fp))
    if not rows or rows[-1]["event"]!="end":
        raise ValueError("Missing sweep end")
    starts=[int(r["vblank"]) for r in rows if r["event"]=="start"]
    if len(starts)!=1: raise ValueError("Expected one sweep")
    start=starts[0]
    end=int(rows[-1]["vblank"])
    width,rem=divmod(end-start,len(DELAYS))
    if rem or not width: raise ValueError("Invalid window length")
    blanks=[int(r["vblank"]) for r in rows if r["event"]=="vb" and int(r["vblank"])>=start]
    if blanks!=list(range(start,end+1)): raise ValueError("Incomplete vblank series")
    phases=[dict(us=0 if control else delay,submits=0,done=0,blocks=0,
                 polls=0,frames=0,max_us=0,masked=0,reads=0) for delay in DELAYS]
    events=Counter()
    pcs=Counter()
    per_blank=Counter()
    outstanding=None
    last_done=None
    gaps=[]
    errors=[]
    frame0=None
    for r in rows:
        vb=int(r["vblank"])
        event=r["event"]
        if event in ("abort","overlap"):
            events[event]+=1
            outstanding=None
            last_done=None
        if vb<start or vb>=end: continue
        phase=phases[(vb-start)//width]
        if event in ("submit","vb") and int(r["delay_us"])!=phase["us"]:
            raise ValueError("Unexpected delay schedule")
        if event=="vb":
            if frame0 is not None:
                phases[(vb-start-1)//width]["frames"]+=int(r["frames"])-frame0
            frame0=int(r["frames"])
        if event=="submit":
            if last_done is not None:
                gap=(int(r["cycles"])-last_done[0])/CYCLES_PER_US
                gaps.append((gap,last_done[1],vb))
                last_done=None
            if outstanding: errors.append("unpaired submit")
            if int(r["expected_cycles"])<phase["us"]*CYCLES_PER_US:
                raise ValueError("Delay absent from scheduler")
            outstanding=(phase,int(r["expected_cycles"]),int(r["cycles"]))
            pcs[r["pc"]]+=1
            per_blank[vb]+=1
            phase["submits"]+=1
            phase["polls"]+=int(r["pads"])
            phase["blocks"]+=int(r["blocks"])
        if event=="done" and outstanding:
            p,expected,tick=outstanding
            last_done=(int(r["cycles"]),int(r["blocks"]))
            elapsed=int(r["elapsed_cycles"])
            if int(r["cycles"])-tick!=elapsed: errors.append("clock mismatch")
            if abs(elapsed-expected)>CYCLES_PER_US*20: errors.append("scheduler deviation")
            p["done"]+=1
            p["max_us"]=max(p["max_us"],round(elapsed/CYCLES_PER_US,2))
            for key in ("masked","reads"):
                p[key]+=int(r[key])
            if int(r["reads"])>=32: events["repeated busy reads"]+=1
            outstanding=None
    if outstanding: events["pending at boundary"]+=1
    if frame0 is not None: phases[-1]["frames"]+=int(rows[-1]["frames"])-frame0
    return dict(start=start,width=width,phases=phases,events=dict(events),
                min_gap_us=min((g[0] for g in gaps),default=None),
                min_after_block_us=min((g[0] for g in gaps if g[1]),default=None),
                gaps_below_4400=[dict(us=g[0],blocks=g[1],next_vblank=g[2]) for g in gaps if g[0]<4400],
                errors=dict(Counter(errors)),max_lists=max(per_blank.values(),default=0),
                submit_pc_counts=dict(pcs.most_common()))

def total(run,key):
    return sum(p[key] for p in run["phases"])

def compare(stress,control):
    if stress["width"]!=control["width"]: raise ValueError("Different windows")
    issues=[]
    for kind,run in (("stress",stress),("control",control)):
        for e in (*run["events"],*run["errors"]): issues.append(kind+" "+e)
        if total(run,"masked"): issues.append(kind+" masked busy reads")
        if run["max_lists"]>1: issues.append(kind+" multiple lists per vblank")
    missed=[p["us"] for p in stress["phases"] if p["us"] and not p["done"]]
    if missed: issues.append("no completions at "+", ".join(str(x) for x in missed)+" µs")
    if not total(control,"done"): issues.append("no control completions")
    if control["gaps_below_4400"]:
        issues.append("short control gap")
    if abs(stress["start"]-control["start"])>2: issues.append("startup timing differs")
    if total(stress,"polls")<total(control,"polls")*.95: issues.append("fewer condition requests")
    if total(control,"frames")>=30 and total(stress,"frames")<total(control,"frames")*.9:
        issues.append("lower render count")
    return issues

def make_row(item,folder,name):
    flags=[module+" · "+", ".join(s["flags"]) for module,s in item["modules"].items() if s["flags"]]
    try:
        meta=folder/(name+".capture.json")
        if meta.exists():
            info=json.loads(meta.read_text())
            if not info["complete"] or info["disc"]!=item["disc"]:
                raise ValueError("Incomplete capture or identity mismatch")
            for suffix in (".csv",".control.csv"):
                file=folder/(name+suffix)
                if hashlib.sha256(file.read_bytes()).hexdigest()!=info["files"][file.name]:
                    raise ValueError("Trace hash mismatch")
        pair=[parse(folder/(name+suffix+".csv"),bool(suffix)) for suffix in ("",".control")]
        flags.extend(compare(*pair))
    except (OSError,ValueError,KeyError,TypeError) as exc:
        return dict(flags=flags+["incomplete pair · "+(type(exc).__name__ if isinstance(exc,OSError) else str(exc))])
    candidates={}
    if item["boot"]!="0WINCEOS.BIN":
        for pc in pair[0]["submit_pc_counts"]:
            # Possible matches only. Reloaded modules may share an address.
            offsets=(int(pc,16)&0xffffff)-0x10000
            candidates[pc]=[k for k,m in item["modules"].items()
                            if any(int(d["after"],16)==offsets for d in m["drivers"])]
    return dict(flags=flags,stress=pair[0],control=pair[1],pc_candidates=candidates)

def html(rows):
    pairs=[r["result"] for r in rows.values() if "stress" in r["result"]]
    counts=[sum(total(r[k],"done") for r in pairs) for k in ("stress","control")]
    collisions=sum(x[k]["events"].get("overlap",0) for x in pairs for k in ("stress","control"))
    aborts=sum(x[k]["events"].get("abort",0) for x in pairs for k in ("stress","control"))
    coverage=0
    for row in rows.values():
        observed={p["us"] for run in (row["result"],row.get("repeat",{}))
                  for p in run.get("stress",{}).get("phases",[]) if p["done"]}
        coverage+=int(set(DELAYS)<=observed)
    stats=(f'<p><strong>{len(pairs)} of {len(rows)} paired runs · {coverage} targets with all delays sampled</strong>'
           f'<br>Initial sweep and control · {counts[0]:,} / {counts[1]:,} completed lists · '
           f'{collisions} overlaps · {aborts} aborts</p>')
    out=['''<!doctype html><html lang=en><meta charset=utf-8>
<title>Maple timing audit</title><style>
body{font:16px/1.5 system-ui;color:#162d36;margin:3% auto;width:94%;max-width:1280px}
h1{letter-spacing:-1px;margin-bottom:0} p{max-width:85ch}small{color:#426478}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th,td{text-align:left;vertical-align:top;padding:.55em;border-bottom:1px solid #dbe5ea}
thead{position:sticky;top:0;background:#124259;color:white}summary{cursor:pointer}
.warn{background:#fff3d8}details table{font-size:14px}details{padding:.4em}
</style><h1>Maple DMA timing audit</h1>''',stats,'''
<p>Stock Flycast startup. Each pair shows delayed / control. Select a title for per-window counts.
The delay extends the whole list. No network patch, user input or live save test is implied.
Build identifies the matching package for the disc.</p>
<p>Control gap measures the shortest interval from completion to the next submission. A delay
longer than that interval could shift the next list if inserted there. Gaps under 4.4 ms
are highlighted even on targets using smaller transfers. A short gap alone is not a failure.</p>
<p>Condition requests include peripheral status checks. Block commands include reads and writes.
Render counts are emulator counters. Short startup windows cannot measure gameplay FPS.
Blank or partial windows need a longer run. Initial counts exclude the later runs shown in details.
The longest list includes the stock transfer time. Even the 8 ms step may coincide with an
otherwise short list. No timing flag does not establish hardware safety.</p>
<table><thead><tr><th>Target and build</th><th>Driver</th><th>Completed lists</th>
<th>Condition requests</th><th>Block commands</th><th>Longest list (ms)</th>
<th>Control gap (ms)</th><th>Findings</th></tr></thead><tbody>''']
    for title,item in sorted(rows.items(),key=lambda x:(not x[1]["result"]["flags"],x[0].lower())):
        result=item["result"]
        flag=result["flags"]
        family=", ".join(d["family"] for d in item["modules"][item["boot"]]["drivers"])
        out.append('<tr class="'+('warn' if flag else '')+'"><td><strong>'+escape(title)+'</strong><br><small>'+
                   escape(item["package"][:12])+'</small></td><td>'+escape(family or "Unknown")+'</td>')
        if "stress" in result:
            pair=result["stress"],result["control"]
            for k in ("done","polls","blocks","max_us"):
                val=lambda r: str(total(r,k)) if k!="max_us" else "%.2f"%(max(p[k] for p in r["phases"])/1000)
                out.append("<td>"+" / ".join(map(val,pair))+"</td>")
            gap=pair[1]["min_gap_us"]
            out.append("<td>"+("%.3f"%(gap/1000) if gap is not None else "—")+"</td>")
        else: out.append('<td colspan="5">Pending</td>')
        follow=item.get("repeat")
        note=" · ".join(flag) or "No timing flag in sample"
        if follow: note+=". Later run — "+(" · ".join(follow["flags"]) or "all steps covered, no timing flag")
        out.append("<td>"+escape(note)+"</td></tr>")
        out.append('<tr><td colspan="8"><details><summary>'+escape(title)+' windows and modules</summary>')
        for run in (result,follow):
            if not run or "stress" not in run: continue
            pair=run["stress"],run["control"]
            out.append('<p>Starting vblank '+str(pair[0]["start"])+' / '+str(pair[1]["start"])+'. '+str(pair[0]["width"])+' vblanks per window. Control always adds zero delay.</p><table><tr><th>Added µs</th><th>Lists done</th><th>Condition</th><th>Block</th><th>Busy reads</th><th>Masked</th><th>Render count</th></tr>')
            for a,b in zip(*(r["phases"] for r in pair)):
                out.append("<tr><td>"+str(a["us"])+"</td>"+''.join(f'<td>{a[k]} / {b[k]}</td>' for k in ('done','polls','blocks','reads','masked','frames'))+"</tr>")
            out.append('</table>')
            for key,desc in (("min_gap_us","Minimum control gap"),("min_after_block_us","Minimum control gap after a block command")):
                if pair[1][key] is not None:
                    out.append("<p>%s %.3f ms</p>"%(desc,pair[1][key]/1000))
            for pc,matches in run["pc_candidates"].items():
                out.append("<p>Submission PC "+escape(pc)+" · possible module "+escape(", ".join(matches) or "unresolved")+"</p>")
        for module,m in item["modules"].items():
            out.append("<p>"+escape(module+" · "+", ".join(d['family'] for d in m["drivers"])+" · "+
                              str(len(m["loops"]))+" potential wait loops")+"</p>")
        out.append("</details></td></tr>")
    return "".join(out)+"</tbody></table></html>"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("catalog",type=Path)
    p.add_argument("logs",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--repeat",type=Path,help="Optional directory of later paired traces")
    a=p.parse_args()
    rows=json.loads(a.catalog.read_text(encoding="utf-8"))
    incomplete=0
    for key,item in rows.items():
        if not re.fullmatch(r"[A-Za-z0-9_-]+",key): p.error("Invalid package stem")
        result=make_row(item,a.logs,key)
        item["result"]=result
        if a.repeat and (a.repeat/(key+".csv")).exists():
            item["repeat"]=make_row(item,a.repeat,key)
            incomplete+=int("stress" not in item["repeat"])
        item["flycast"]="paired startup" if "stress" in result else "incomplete"
        incomplete+=int("stress" not in result)
        if result["flags"]: print(key,result["flags"])
    a.output.parent.mkdir(parents=True,exist_ok=True)
    a.output.with_suffix(".json").write_text(json.dumps(rows,indent=2),encoding="utf-8")
    a.output.with_suffix(".html").write_text(html(rows),encoding="utf-8")
    print(len(rows),"targets,",incomplete,"incomplete pairs")
    return int(bool(incomplete))

if __name__=="__main__":
    raise SystemExit(main())
