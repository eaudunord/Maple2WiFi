"""Offline Dreamcast Maple driver compatibility survey. Standard library only."""
import argparse
import csv
import hashlib
import html
import json
import re
import shlex
import struct
import zipfile
from pathlib import Path, PurePosixPath

if __package__:
    from .maple_audit import screen
else:
    from maple_audit import screen

VERSION = 4
Q3 = "42b40b4f2e94b56f16d81fbb132987a48f231a5d02962d0498e8e5a917cdd5ae"
AFO = "d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b"
ANCHORS = {"open": (0x1176ce, 110), "close": (0x117818, 46),
           "event": (0x117890, 32), "maple": (0x11a41c, 68),
           "block": (0x13fd00, 3988)}
MAX = 32 * 1024 * 1024


def sha(b):
    return hashlib.sha256(b).hexdigest()


def need(ok, message):
    if not ok:
        raise ValueError(message)


class Disc:
    """Read ISO9660 directory records and requested files only. Never mount or extract."""
    def __init__(self, path):
        lines = path.read_text(encoding="utf-8-sig").strip().splitlines()
        self.tracks = []
        for line in lines[1:]:
            _, lba, kind, stride, name, offset = shlex.split(line)
            track = (path.parent / name).resolve()
            need(track.parent == path.parent.resolve(), "Track outside image directory")
            self.tracks.append((int(lba), int(kind), int(stride), track, int(offset)))
        need(self.tracks and len(self.tracks) == int(lines[0]), "Incomplete GDI")
        ip = self.read(45000, 2048)
        self.disc_id = ip[32:48].decode("ascii", "replace").strip(" \0")
        self.product = ip[64:74].decode("ascii", "replace").strip(" \0")
        self.revision = ip[74:80].decode("ascii", "replace").strip(" \0")
        self.boot = ip[96:112].decode("ascii", "replace").strip(" \0").upper()
        pvd = self.read(45016, 2048)
        need(pvd[:6] == b"\x01CD001", "Missing high-density ISO9660 descriptor")
        self.files = {}
        self.seen = set()
        self.walk("", pvd[156:])

    def read(self, lba, size):
        need(0 <= size <= MAX and lba >= 45000, "Invalid extent or oversized module")
        start, kind, stride, path, offset = max((t for t in self.tracks if t[0] <= lba),
                                                 key=lambda t: t[0])
        need(kind == 4 and stride in (2048, 2352) and offset >= 0, "Unsupported track")
        with path.open("rb") as f:
            f.seek(offset + (lba-start)*stride)
            raw = f.read(((size+2047)//2048)*stride)
        if stride == 2352 and size:
            skip = {1: 16, 2: 24}.get(raw[15] if len(raw) >= 16 else 0)
            need(skip is not None, "Bad raw data sector")
            raw = b"".join(raw[i+skip:i+skip+2048] for i in range(0, len(raw), stride))
        need(len(raw) >= size, "Short track read")
        return raw[:size]

    def walk(self, prefix, record):
        sector, size = extent(record)
        if sector in self.seen:
            return
        need(len(self.seen) < 8192 and prefix.count("/") < 32 and size <= 4194304, "Directory limit")
        self.seen.add(sector)
        data = self.read(sector, size)
        i = 0
        while i < size:
            if not data[i]:
                i = (i//2048+1)*2048
                continue
            r = data[i:i+data[i]]
            need(len(r) >= 34 and len(r) >= 33+r[32], "Invalid directory record")
            i += len(r)
            name = r[33:33+r[32]]
            if name in (b"\0", b"\1"):
                continue
            key = prefix + name.decode("ascii", "replace").split(";")[0].upper()
            if r[25] & 2:
                self.walk(key + "/", r)
            else:
                need(not (r[25] & 128), "Multi-extent files unsupported")
                self.files[key] = extent(r)

    def get(self, member):
        return self.read(*self.files[member.upper()])


def extent(record):
    return struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]


def members(patch):
    with zipfile.ZipFile(patch) as z:
        return [re.sub(r"\.xdelta$", "", n.replace("\\", "/"), flags=re.I).upper()
                for n in z.namelist() if not n.endswith("/")]


def executable(m):
    return m.endswith((".BIN", ".DLL", ".EXE", ".OVL", ".JPN", ".SEA")) and m != "BOOTSECTOR/IP.BIN"


def hits(data, pattern):
    result = []
    i = 0
    while len(result) < 32:
        i = data.find(pattern, i)
        if i < 0:
            break
        if i % 2 == 0:
            result.append(i)
        i += 1
    return result


def signatures(data):
    need(sha(data) == Q3, "Reference must be the stock US Q3_USA.BIN v0.800")
    return {k: data[x:x+n] for k, (x, n) in ANCHORS.items()}


def analyze(data, sig):
    matches = {k: hits(data, pat) for k, pat in sig.items()}
    prefix = {k: hits(data, pat[:16]) for k, pat in sig.items() if k != "block"}
    tables = []
    if all(len(matches[k]) == 1 for k in ("open", "close", "event")):
        for base in (0x8c010000, 0x0c010000):
            ptrs = struct.pack("<III", *(base+matches[k][0] for k in ("open", "close", "event")))
            tables.extend((base, off) for off in hits(data, ptrs) if off % 4 == 0)
    pointers = []
    if len(tables)==1 and len(matches["maple"])==1:
        entry = tables[0][0]+matches["maple"][0]
        pointers = [hex(x) for x in hits(data, struct.pack("<I",entry)) if x%4==0]
    spacing = [int(x,16)-matches["maple"][0] for x in pointers]
    layout = "Q3/AFO" if spacing == [-6856,-6248,-5996] else "Other" if pointers else "Unresolved"
    exact = sha(data)
    if exact in (Q3, AFO):
        status = "Existing port"
    elif len(tables) == 1 and len(matches["maple"]) == 1:
        status = "Full signature" if len(matches["block"]) == 1 else "Storage review"
    elif all(len(matches[k]) == 1 for k in ("open", "close", "event")):
        status = "DTE only"
    elif any(prefix[k] for k in ("open", "close", "event")):
        status = "Partial"
    else:
        status = "No DTE match"
    return dict(sha256=exact, size=len(data), result=status, layout=layout, maple_pointers=pointers,
                dma_audit=screen(data),
                matches={k: [hex(x) for x in v] for k, v in matches.items()},
                prefix16={k: [hex(x) for x in v] for k, v in prefix.items()},
                tables=[dict(base=hex(b), offset=hex(p)) for b,p in tables],
                g2_literals=sum(data.count(struct.pack("<I", x)) for x in (0xa0600400,0xa0600480)),
                scif_literals=data.count(struct.pack("<I", 0xffe80000)))


def scan(job, sig, cache):
    path = Path(job["source"])
    disc = Disc(path) if path.suffix.lower() == ".gdi" else None
    files = job.get("modules", {})
    if not files:
        if job.get("dcp"):
            names = [m for m in members(job["dcp"]) if executable(m)]
        elif disc:
            names = [m for m, (_, n) in disc.files.items() if executable(m) and 16384 <= n <= MAX]
        else:
            names = [path.name]
        files = {m: "Unclassified" for m in names}
    need(files, "No candidate modules")
    for name, role in files.items():
        row = {k:v for k,v in job.items() if k not in ("modules","source","dcp")}
        checks = row.pop("verification", {}).get(name, [])
        expected = row.pop("verified_source", {}).get(name)
        row.update(disc_id=disc.disc_id if disc else "", module=name, role=role, product=disc.product if disc else "",
                   revision=disc.revision if disc else "", boot=disc.boot if disc else "")
        try:
            if disc:
                data = disc.get(name)
            else:
                need(path.stat().st_size <= MAX, "Module exceeds size limit")
                data = path.read_bytes()
            digest = sha(data)
            if digest not in cache:
                cache[digest] = analyze(data, sig)
            row.update(cache[digest])
            if checks:
                row["verification"] = checks if expected == digest else ["Historical baseline differs or unknown"]
        except (ValueError, OSError, KeyError, struct.error) as exc:
            row.update(result="Unavailable", error=str(exc))
        yield row

def output(rows, directory):
    enc = lambda x: json.dumps(x, indent=2, ensure_ascii=False)
    (directory/"results.json").write_text(enc(rows), encoding="utf-8")
    names = ["title","product","revision","disc_id","module","role","family","result","boot","size",
             "sha256",*ANCHORS,"tables","layout","maple_pointers","g2_literals","scif_literals","group","patches",
             "dma_audit","session","notes","verification","evidence","error"]
    with (directory/"results.csv").open("w", newline="", encoding="utf-8-sig") as f:
        w = csv.writer(f)
        w.writerow(names)
        for r in rows:
            flat = {**r, **r.get("matches", {})}
            def cell(x):
                if isinstance(x, list):
                    return " | ".join(v if isinstance(v, str) else json.dumps(v) for v in x)
                if isinstance(x, str) and x.startswith(("=", "+", "-", "@")):
                    return "'" + x
                return x
            w.writerow([cell(flat.get(k,"")) for k in names])
    e = lambda v: html.escape(str(v), quote=True)
    def options(key):
        return "".join(f'<option>{e(v)}</option>' for v in sorted({r.get(key,"") for r in rows}) if v)
    cards = []
    for r in sorted(rows,key=lambda x:(x["title"],x.get("module",""))):
        marks = []
        for key in ANCHORS:
            hits_ = r.get("matches",{}).get(key,[])
            prefix = r.get("prefix16",{}).get(key,[])
            mark = "1" if len(hits_) == 1 else "many" if hits_ else "short" if prefix else "–"
            marks.append(f'<span class="{"ok" if mark=="1" else "no"}" title="{e(key)} {e(hits_ or prefix)}">{mark}</span>')
        tables = r.get("tables",[])
        meta = " · ".join(str(r[k]) for k in ("product","revision","family","group") if r.get(k))
        info = [(k, r.get(k)) for k in ("sha256","size","disc_id","boot","matches","tables","layout","maple_pointers","prefix16",
                                         "dma_audit","g2_literals","scif_literals","patches","verification","session","error")]
        more = "".join(f'<dt>{e(k)}</dt><dd>{e(json.dumps(v,ensure_ascii=False) if isinstance(v,(dict,list)) else v)}</dd>'
                       for k,v in info if v or v==0)
        attrs = " ".join(f'data-{k}="{e(r.get(k,""))}"' for k in ("title","role","result","group","layout"))
        cards.append(f'''<details {attrs}><summary><div><strong>{e(r["title"])}</strong><small>{e(meta)}</small></div>
        <div>{e(r.get("module",""))}<small>{e(r.get("role",""))}</small></div>
        <div class="marks">{"".join(marks)}<span class="{"ok" if len(tables)==1 else "no"}">{len(tables)}</span></div>
        <b>{e(r["result"])}</b></summary><section>{e(r.get("notes",""))}<dl>{more}</dl></section></details>''')
    page = '''<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Maple2WiFi · Compatibility survey</title>
<style>
*{box-sizing:border-box}body{margin:0 auto;padding:36px 4%;max-width:1420px;font:15px/1.5 system-ui;background:#f4f6f8;color:#172b3e}
header{font-weight:bold;letter-spacing:2px;color:#006e65}h1{margin:10px 0;font-size:32px}p{max-width:94ch}
nav{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:24px 0 14px}
input,select{font:inherit;padding:9px 12px;border:1px solid #bccbd1;border-radius:6px;background:white}input{flex:1}
summary,.head{display:grid;grid-template-columns:1.45fr 1.12fr 1.55fr .94fr;align-items:center;gap:10px;padding:13px 16px;overflow-wrap:anywhere}
.head{background:#15324b;color:white;font-size:13px}details{background:white;border-bottom:1px solid #dfe6e9}summary{cursor:pointer}summary:hover,details[open] summary{background:#eaf4f4}
small{display:block;color:#50667a}b{font-size:14px}strong:before{content:"+ ";color:#08766b}details[open] strong:before{content:"− "}
.marks{display:grid;grid-template-columns:repeat(6,1fr);text-align:center;gap:2px;font-size:12px}.ok,.no{padding:5px 0;border-radius:5px}.ok{background:#d4f3e7;color:#005848}.no{color:#6b7886;background:#f0f3f6}
section{padding:18px 22px}dl{display:grid;grid-template-columns:130px 1fr;gap:6px;font-size:13px}dt{font-weight:bold}dd{margin:0;font-family:monospace;overflow-wrap:anywhere}
#count{font-weight:bold;color:#006e65} @media(max-width:850px){summary,.head{grid-template-columns:1fr 1fr}.marks{grid-column:1/-1}dl{display:block}dd{margin-bottom:8px}body{padding:16px}}
</style><header>MAPLE2WIFI / DREAMCAST</header><h1>Driver compatibility survey</h1>
<p>One row per module. Expand a row for file offsets, SHA-256, provenance and review notes. A full signature is a candidate for manual review. It does not establish safe storage, compatible timing or successful play.</p>
<p>Green 1 means one exact match. Short means only the 16-byte prefix matched. Table counts matching Open, Close and SetEvent pointers at the two tested image bases. The Q3/AFO layout means the three references to the Maple routine have the same relative positions. Browser and companion files are separate from game networking.</p>
<nav><input type="search" placeholder="Find a title, module or product ID" aria-label="Search">'''
    for key,label in (("layout","All layouts"),("group","All sources"),("role","All roles"),("result","All results")):
        page += f'<select aria-label="{label}" id="{key}"><option value="">{label}</option>{options(key)}</select>'
    page += '''<span id="count"></span></nav><div class="head"><div>Game / build</div><div>Module / role</div>
    <div class="marks"><span>Open</span><span>Close</span><span>Event</span><span>Maple</span><span>Block</span><span>Table</span></div><div>Finding</div></div>'''
    page += "".join(cards) + '''<script>
const find=document.querySelector("input"),filters=[...document.querySelectorAll("select")];
function refresh(){let titles=new Set(),n=0;
for(let r of document.querySelectorAll("details")){
r.hidden=filters.some(f=>f.value && r.dataset[f.id]!==f.value)||!r.querySelector("summary").textContent.toLowerCase().includes(find.value.trim().toLowerCase());
if(!r.hidden){n++;titles.add(r.dataset.title)}}
document.getElementById("count").textContent=titles.size+" builds / "+n+" modules"}
document.addEventListener("input",refresh);refresh()</script></html>'''
    (directory/"index.html").write_text(page, encoding="utf-8")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sources", nargs="*", type=Path, help="GDI images or individual executable files")
    p.add_argument("--reference", required=True, type=Path, help="Original US Quake III GDI or Q3_USA.BIN")
    p.add_argument("--manifest", type=Path, help="Local JSON list of targets with optional evidence")
    p.add_argument("--dcp", type=Path, help="Restrict one GDI to executable names in this patch")
    p.add_argument("--out", default=Path("build/survey"), type=Path)
    p.add_argument("--evidence", type=Path, help="Prior results.json to annotate exact file hashes")
    p.add_argument("--fresh", action="store_true", help="Ignore previously cached signature results")
    args = p.parse_args()
    if not args.sources and not args.manifest:
        p.error("Specify source files or --manifest")
    if args.dcp and (len(args.sources)!=1 or args.sources[0].suffix.lower()!=".gdi"):
        p.error("--dcp needs exactly one GDI")
    ref = args.reference
    sig = signatures(Disc(ref).get("QUAKE3/Q3_USA.BIN") if ref.suffix.lower()==".gdi" else ref.read_bytes())
    jobs = json.loads(args.manifest.read_text(encoding="utf-8")) if args.manifest else []
    for f in args.sources:
        jobs.append(dict(title=f.stem, source=str(f), dcp=str(args.dcp) if args.dcp else None))
    args.out.mkdir(parents=True,exist_ok=True)
    store = args.out/"cache.json"
    cache = {}
    if store.exists() and not args.fresh:
        old = json.loads(store.read_text(encoding="utf-8"))
        if old.get("version")==VERSION:
            cache = old["items"]
    rows = []
    initial = set(cache)
    for job in jobs:
        try:
            rows.extend(scan(job,sig,cache))
        except (ValueError,OSError,KeyError,IndexError,struct.error,zipfile.BadZipFile) as exc:
            rows.append(dict(title=job["title"], result="Unavailable", error=str(exc)))
    if args.evidence:
        history = {}
        for oldrow in json.loads(args.evidence.read_text(encoding="utf-8")):
            if oldrow.get("sha256"):
                history.setdefault(oldrow["sha256"], []).append(oldrow)
        for row in rows:
            found = history.get(row.get("sha256"), [])
            if found:
                row["evidence"] = [dict(title=r["title"], module=r["module"],
                                         notes=r.get("notes",""), session=r.get("session",""))
                                   for r in found]
    store.write_text(json.dumps(dict(version=VERSION,items=cache)),encoding="utf-8")
    output(rows,args.out)
    missing = sum(r["result"]=="Unavailable" for r in rows)
    print(f"{len(jobs)} builds, {len(rows)} modules, {len(cache)-len(initial)} new hashes, {missing} unavailable")
    return int(missing>0)


if __name__ == "__main__":
    raise SystemExit(main())
