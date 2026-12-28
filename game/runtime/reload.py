"""Build a private MRL1 reload experiment from a trusted GDI and edited BIN files."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "tools"))
from compat_scan import Disc, need, sha
from library_plans import browser_sites, GINXFER, ginsu_dispatch, handoff, users, runtime as rt

BASE = 0x8C004000
APP = 0x8C010000
LOW = 0x8C008300
MAX = 6 * 1024 * 1024
EMBEDDED_SHA = "0755e23dd7bfd13882beffaeb8b37ac02d3804289ff3021c528ddef0b7a38dfb"
UT_BOOT = "3bc993b6b480feebbc83d1d6c928758cd6ee0db829f552dd0eb658c02aa86c90"
crc = zlib.crc32


def link_base(b):
    return APP if rt.word(b,44)&0x80000000 else 0x0c010000


def katana(b):
    return (3988 <= len(b) <= MAX and crc(b[:44]) == 0xfe561ab9 and
            link_base(b) + 48 <= rt.word(b, 44) < link_base(b) + len(b) and not rt.word(b, 44) % 2)


def spans(old, new):
    need(len(old) == len(new), "Changing executable length is unsupported")
    start = None
    for i, (a, b) in enumerate(zip(old, new)):
        if a != b and start is None:
            start = i
        elif a == b and start is not None:
            yield start, new[start:i]
            start = None
    if start is not None:
        yield start, new[start:]


def dreamkey_loader(disc):
    # The same DreamKey library also ships on discs with no MAIGO at
    # the root or with a different launcher. Preserve their exit paths.
    name="MAIGO.BIN"
    return (name in disc.files and disc.files[name][1]==14856 and
            sha(disc.get(name))=="55d89bfb608806138f5c675ba2187a99a0b4e2f11f7f65048c3f406b8993826a")


def launcher_sites(b, gin, maigo, dreamkey_read=False):
    """Derive adapter sites from the library, never from product or filename."""
    fix, protected, kinds = {}, [(0, 48)], []
    reader = 0
    if link_base(b)!=APP:
        # No validated P0 secondary launcher. Permit standalone DTE only.
        return fix, protected, kinds, reader
    if gin:
        off = ginsu_dispatch(b)
        if off is not None:
            fix[off+4] = 0x430bd308
            fix[off+40] = "enter8" if b[off+3] == 0x38 else "enter9"
            protected.append((off-6, off+52))
            kinds.append("GINSU")
    # Some programs read MAIGO for a later return, then launch through a
    # different, embedded copy. Only touch a complete, referenced image.
    embedded = []
    for literal in rt.ptr(b,0x8c00e004):
        start = literal-0x428
        if start<0 or start%4 or sha(b[start:start+14856])!=EMBEDDED_SHA:
            continue
        refs = rt.ptr(b,APP+start)
        need(len(refs)==1 and refs[0]%4==0 and users(b,refs[0]) in ([62],[54]),
             "Unrecognized embedded launcher reference")
        embedded.append((start,refs[0]))
    need(len(embedded)<=1, "Ambiguous embedded loader")
    if embedded:
        start, ref = embedded[0]
        at = start+0x360
        fix.update({at:0xd0012026, at+4:0x0009402b, at+8:"arrive"})
        protected.extend([(start,start+14856),(ref-64,ref+4)])
        kinds.append("embedded")
    if maigo:
        for p in rt.ptr(b, LOW):
            if p % 4:
                continue
            refs = users(b, p)
            # DreamKey reads a launcher into LOW and then calls LOW via
            # the same literal. Leave both users intact and arm the verified
            # launcher immediately after the private file reader returns.
            if (dreamkey_read and refs == [94, 76] and p >= 162 and
                    crc(b[p-162:p-44]) == 0x1d7a5ebe and
                    users(b,p+4) == [102]):
                fn = rt.word(b,p+4)
                off = fn-APP
                need(0 <= off <= len(b)-64 and not off%2 and
                     crc(b[off:off+64]) == 0xace37ecf,
                     "Unknown shared-destination DreamKey reader")
                need(not reader or reader == fn, "Conflicting read callbacks")
                reader = fn
                fix[p+4] = "after_read"
                protected.extend([(p-162,p+24),(off,off+64)])
                kinds.append("DreamKey low-read")
                continue
            if len(refs) != 1:
                continue
            j = p - refs[0]
            if j < 20 or j+12 > len(b):
                continue
            sig = crc(b[j-20:j+12])
            if (refs[0], sig) in ((56, 0x900cc38a), (62, 0x7fee76ca), (186, 0x844d5242)):
                fix[p] = "low_jump"
                protected.append((j-20, j+12))
                kinds.append("low-call" if refs[0] == 186 else "low-jump")
            site = 0
            if refs == [34] and p >= 112 and crc(b[p-112:p-28]) == 0xf7373fe3:
                site, distance = p-12, 62
                protected.append((p-112, p+4))
            if refs == [140] and crc(b[p-140:p-70]) == 0x8ae1dfac:
                site, distance = p-4, 132
                protected.append((p-140, p+4))
            # Several wrappers pass LOW both as a read destination and as
            # executable code. Intercept only the private read callback.
            for dist, back, size, digest, delta, user in (
                    (40,148,116,0xb7aa5480,-16,90),
                    (46,160,120,0xbe529224,-20,98),
                    (114,160,64,0xa5d7f534,4,122)):
                if refs==[dist] and p>=back and crc(b[p-back:p-back+size])==digest:
                    site, distance = p+delta, user
                    protected.append((p-back,p+8))
            if site:
                fn = rt.word(b, site)
                need(users(b, site) == [distance] and APP <= fn < APP+len(b) and fn % 2 == 0,
                     "Unexpected disc reader or shared reader literal")
                need(not reader or reader == fn, "Conflicting read callbacks")
                reader = fn
                fix[site] = "after_read"
                kinds.append("low-read")
    return fix, protected, kinds, reader


def plan(disc, replacements, modem=False, events=False, dreamkey_return=False):
    need(not events or modem, "Event callbacks require modem mode")
    need(disc.boot == "1ST_READ.BIN", "Unsupported boot path")
    ip = disc.read(45000, 32768)
    need(ip[:16] == b"SEGA SEGAKATANA ", "Expected Katana IP")
    names = [disc.boot] + sorted(f for f in disc.files if f != disc.boot and
                                 f.endswith(".BIN") and 3988 <= disc.files[f][1] <= MAX)
    need(set(replacements) <= set(names), "Unknown file or unsupported asset")
    gin = any(f.endswith("GINXFER.BIN") and sha(disc.get(f)) == GINXFER for f in names)
    loaders = set()
    for name in names:
        if disc.files[name][1] == 14856:
            raw = disc.get(name)
            if (handoff(raw) or {}).get("offset") == 0x362:
                if modem:
                    from reload_modem import reset_pair, slot_literals
                    need(reset_pair(raw,0x704) and slot_literals(raw)=={0x704,0x708},
                         "Unknown low loader modem access in "+name)
                loaders.add(crc(raw))
    if dreamkey_return:
        need(loaders=={0x0c2470a3}, "Requires the verified SG_DPLDR layout alone")
    rows = []
    seen_images = {}
    dk_read = dreamkey_loader(disc)
    for name in names:
        b = disc.get(name)
        if not katana(b):
            need(name not in replacements and name != disc.boot, "Unknown startup in " + name)
            continue
        if link_base(b)!=APP:
            if modem and name!=disc.boot:
                from reload_modem import slot_literals
                need(not slot_literals(b), "Uncovered secondary P0 modem access in "+name)
            need(name not in replacements, "P0 data edits are outside this experiment")
            if name!=disc.boot:
                continue
        identity = sha(b)
        desired = sha(replacements[name]) if name in replacements else None
        need(seen_images.setdefault(identity, desired)==desired,
             "Identical executable copies require identical edits")
        fix, protected, kinds, reader = launcher_sites(b, gin, bool(loaders), dk_read)
        if dreamkey_return and name!=disc.boot:
            try:
                exit_site=browser_sites(b)["sites"]["exit"]["offset"]
            except (ValueError, IndexError, struct.error):
                pass
            else:
                need(exit_site not in fix, "Exit site already in use")
                fix[exit_site]="exit_vector"
                protected.append((exit_site-138,exit_site+4))
                kinds.append("DreamKey return")
        data = replacements.get(name)
        net = None
        if modem:
            from reload_modem import modem_sites, launcher_probes, slot_literals
            net = modem_sites(b, fix, events)
            if not net and slot_literals(b):
                probes = launcher_probes(b)
                need(probes and kinds and data is None and link_base(b)==APP,
                     "Uncovered modem access in "+name)
                need(not set(probes).intersection(fix), "Launcher probe conflict")
                fix.update(probes)
                kinds.append("standalone modem probe")
            need(not net or data is None, "Separate raw edits from network modules")
            # UT US checks the cable in its bootstrap, before UTDC.BIN runs.
            # Keep this in the module plan so a return boot repeats the fix.
            if identity == UT_BOOT:
                need(0xb8 not in fix and b[0xb8:0xbc] == bytes.fromhex("03881189"),
                     "Unexpected UT cable check")
                rgb = b[:0xb8] + bytes.fromhex("02c8118b") + b[0xbc:]
                need(sha(rgb) == "d0fcf8dff1d6729156fc10a25639d969f952ad73a664f1e15b571057a0dcdda0",
                     "UT RGB bootstrap differs from SCIF")
                fix[0xb8] = rt.word(rgb, 0xb8)
                kinds.append("UT RGB")
        if name != disc.boot and not fix and data is None:
            continue
        if data is not None:
            need(data != b, "Unchanged replacement " + name)
            reserved = tuple(fix)
            for offset, run in spans(b, data):
                end = offset + len(run)
                need(not any(offset < q and end > p for p, q in protected), "Reserved startup or library span")
                need(not any(offset < p+4 and end > p for p in reserved), "Resident write conflict")
                need(len(run) <= 16384 and len(fix) < 1024, "Too many bytes or separate runs")
                fix[offset] = run
        sites = []
        end = 0
        for pos, val in sorted(fix.items()):
            size = len(val) if isinstance(val, bytes) else 4
            need(pos >= end and pos+size <= len(b) and (isinstance(val, bytes) or not pos % 4),
                 "Overlapping, unaligned or out of range site")
            sites.append(dict(offset=pos, before=b[pos:pos+size].hex(),
                              value=val.hex() if isinstance(val, bytes) else val,
                              edit=isinstance(val, bytes)))
            end = pos+size
        row = dict(name=name, size=len(b), crc=crc(b), prefix=crc(b[:256]), sha256=identity,
                   entry=rt.word(b, 44), reader=reader, kinds=kinds, sites=sites, network=net,
                   edited_sha256=desired)
        for r in rows:
            if (r["prefix"], r["size"], r["crc"]) == (row["prefix"], row["size"], row["crc"]):
                need(r["sha256"] == row["sha256"] and r["sites"] == sites, "Ambiguous executable identity")
                break
        else:
            rows.append(row)
    need(rows and rows[0]["name"] == disc.boot and (rows[0]["kinds"] or rows[0]["network"]), "No recognized primary launch adapter")
    if dreamkey_return:
        need(rows[0]["reader"] and sum("DreamKey return" in r["kinds"] for r in rows)==1,
             "Require a single verified DreamKey return and a primary disc reader")
    need(len(rows) <= 48, "Module directory too large")
    need(not modem or any(r["network"] for r in rows), "No supported network modules")
    need(modem or replacements, "Empty plan")
    need(rows[0]["kinds"] or len(rows)==1, "No way to reach secondary modules")
    return dict(source=sha(ip+disc.get(disc.boot)), rows=rows, loaders=sorted(loaders), gin=gin)


def render(m):
    rows = m["rows"]
    out = ["#define PRIMARY_ENTRY " + hex(rows[0]["entry"]),
           "#define MAX_SIZE " + str(max(r["size"] for r in rows)),
           "static const U loaders[]={" + ",".join(map(hex,m["loaders"] or [0])) + "};"]
    modules = []
    for i, r in enumerate(rows):
        fixes = []
        for j, s in enumerate(r["sites"]):
            value = s["value"]
            length = 0
            if s["edit"]:
                data = bytes.fromhex(value)
                length = len(data)
                value = f"bytes_{i}_{j}"
                out.append("static const B " + value + "[]={" + ",".join(map(str, data)) + "};")
            fixes.append("{%d,%d,(U)%s}" % (s["offset"], length, value))
        if fixes:
            out.append(f"static const Fix fx{i}[]={{" + ",".join(fixes) + "};")
        modules.append("{%s,%s,%s,%s,%s,%d}" % (
            hex(r["prefix"]), r["size"], hex(r["crc"]), hex(r["reader"]), f"fx{i}" if fixes else "0", len(fixes)))
    out.append("static const Module modules[]={" + ",".join(modules) + "};")
    return "\n".join(out)


def compile_plan(m, label):
    need(not (any(r["sha256"] == UT_BOOT for r in m["rows"]) and
              any(r["network"] for r in m["rows"])),
         "UT networking requires reload.py --ut-bba")
    title = label.encode("ascii")
    need(1 <= len(title) <= 47 and all(32 <= x <= 126 for x in title), "Use 1–47 printable ASCII characters")
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp)
        (path/"reload_plan.h").write_text(render(m))
        flags = ["-DRELOAD_RETURN"] if any("DreamKey return" in r["kinds"] for r in m["rows"]) else []
        if any(r["network"] for r in m["rows"]):
            from reload_modem import render_modem
            (path/"bindings.h").write_text(render_modem(m["rows"]))
            flags.append("-DRELOAD_MODEM")
        subprocess.run(["sh-elf-gcc", "-m4-single-only", "-ml", "-Os", "-ffreestanding",
                        "-fno-builtin", "-fno-common", "-nostdlib", "-I.",
                        *flags, "-Wl,--defsym,m2w_low=1,-T,"+str(HERE/"runtime.ld"),
                        str(HERE/"reload.c"), "-o", "reload.elf"], cwd=tmp, check=True)
        subprocess.run(["sh-elf-objcopy","-O","binary","reload.elf","reload.bin"], cwd=tmp, check=True)
        syms = subprocess.check_output(["sh-elf-nm","-n","reload.elf"], cwd=tmp, text=True)
        m["symbols"] = {n:int(a,16) for a,k,n in (s.split() for s in syms.splitlines() if s.strip())}
        sections = subprocess.check_output(["sh-elf-size","-A","reload.elf"], cwd=tmp, text=True)
        m["span"] = max(int(v[1])+int(v[2]) for v in map(str.split, sections.splitlines())
                        if v and v[0] in (".text",".data",".bss")) - BASE
        code = (path/"reload.bin").read_bytes()
    entry = m["symbols"]["_first"] - BASE
    need(0 <= entry < len(code) <= m["span"] <= 16384 and not entry%2, "Invalid resident extent")
    m["payload"] = len(code)
    m["payload_sha256"] = sha(code)
    return struct.pack("<4sIII32s32s48s", b"MRL1",m["rows"][0]["size"],128+len(code),entry,
                       bytes.fromhex(m["source"]),hashlib.sha256(code).digest(),title)+code


def verify_plan(disc, m):
    """Replay linked writes against the local preimages without saving executables."""
    need(sha(disc.read(45000,32768)+disc.get(disc.boot))==m["source"], "Disc identity changed")
    for row in m["rows"]:
        image = bytearray(disc.get(row["name"]))
        need(sha(image)==row["sha256"], "Module changed during build")
        for site in row["sites"]:
            start = site["offset"]
            original = bytes.fromhex(site["before"])
            end = start+len(original)
            need(image[start:end]==original, "Linked preimage mismatch")
            value = site["value"]
            if site["edit"]:
                data = bytes.fromhex(value)
            else:
                if isinstance(value,str):
                    value = m["symbols"]["_"+value]
                    need(BASE<=value<BASE+m["span"], "Binding outside resident")
                data = struct.pack("<I",value)
            need(len(data)==len(original), "Write length mismatch")
            image[start:end] = data
        row["bound_sha256"] = sha(image)


def inspect(disc):
    """Inventory candidates without authorizing any writes or requiring a compiler."""
    from reload_modem import recognize
    names = [n for n, (_,size) in disc.files.items()
             if n.endswith(".BIN") and 3988 <= size <= MAX]
    gin = any(n.endswith("GINXFER.BIN") and sha(disc.get(n))==GINXFER for n in names)
    low = any(disc.files[n][1]==14856 and
              (handoff(disc.get(n)) or {}).get("offset")==0x362 for n in names)
    dk_read = dreamkey_loader(disc)
    for name in sorted(names):
        b = disc.get(name)
        if not katana(b):
            if name==disc.boot:
                yield name, [], "unknown startup"
            continue
        if link_base(b)!=APP and name!=disc.boot:
            continue
        _, _, kinds, _ = launcher_sites(b, gin, low, dk_read)
        status = ""
        for events in (False, True):
            try:
                n, _ = recognize(b, events)
                status = " ".join([n["kind"], *n["components"]])
                if n["kind"]=="plain":
                    status += " (event callbacks optional)"
                break
            except (IndexError, ValueError, struct.error) as err:
                status = str(err)[:90]
        else:
            from reload_modem import launcher_probes, slot_literals
            if slot_literals(b):
                status = ("standalone modem probe" if kinds and launcher_probes(b)
                          else "uncovered modem access: "+status)
        yield name, kinds, status


def ut_package(path):
    """Use the verified NexGenDcLan driver, including the bootstrap RGB fix."""
    import os
    import ports
    import low_trial
    path=path.resolve()
    disc=Disc(path)
    ip=disc.read(45000,32768)
    app=disc.get("1ST_READ.BIN")
    identity=hashlib.sha256(ip+app).digest()
    need(identity.hex()=="10ba071256df1581410cc2e5af0fe7493a7307fd3bd9ff5d1502aa56b58e62fb",
         "Expected stock Unreal Tournament US")
    with tempfile.TemporaryDirectory() as tmp:
        original=Path.cwd()
        try:
            os.chdir(tmp)
            ports.main("ut_lan",path)
        finally:
            os.chdir(original)
        m,code,end=low_trial.build(tmp)
    sy=m["symbols"]
    need(BASE<=m["entry"]<BASE+len(code)<=end<=BASE+16384 and
         all(k in sy for k in ("_lan_open","_lan_final","_lan_send","_lan_complete")) and
         "_dte_open" not in sy, "Invalid broadband resident")
    m.update(gdi=str(path),source=identity.hex(),span=end-BASE,resident_sha256=sha(code))
    return m,struct.pack("<4sIII32s32s48s",b"MRL1",len(app),128+len(code),m["entry"]-BASE,
                         identity,hashlib.sha256(code).digest(),b"Unreal Tournament US - Broadband + RGB")+code


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("gdi", type=Path)
    p.add_argument("output", type=Path, nargs="?")
    p.add_argument("--inspect", action="store_true", help="Read-only launcher and modem survey")
    p.add_argument("--files", type=Path, help="Edited files with original disc-relative paths")
    p.add_argument("--ut-bba", action="store_true", help="UT US broadband gameplay and RGB")
    p.add_argument("--modem", action="store_true", help="Experimental offline Katana binding trial")
    p.add_argument("--dreamkey-return", action="store_true", help="Opt in to validated SG_DPLDR command 3 return")
    p.add_argument("--events", action="store_true", help="Use event mask and CONNECT callbacks on gameplay DTE")
    p.add_argument("--manifest", type=Path, help="Private review record with preimages")
    p.add_argument("--label", default="Reload experiment")
    args=p.parse_args()
    if args.inspect:
        need(not any((args.output,args.manifest,args.files,args.modem,args.ut_bba,args.events,args.dreamkey_return)),
             "Use --inspect alone with the GDI")
        print("Static candidates only. Confirm actual transitions and callback behavior.")
        for name, kinds, status in inspect(Disc(args.gdi.resolve())):
            print(name, ", ".join(kinds) or "no launcher", "|", status)
        return
    need(args.output and args.output.suffix.lower()==".m2w","Expected .m2w output")
    if args.manifest:
        need(args.manifest.suffix.lower()==".json","Expected .json manifest")
    edits={}
    if args.files:
        need(args.files.is_dir(), "Missing input folder")
        for f in args.files.rglob("*"):
            if f.is_file():
                name=f.relative_to(args.files).as_posix().upper()
                need(name not in edits and f.stat().st_size<=MAX,"Duplicate or oversized edit")
                edits[name]=f.read_bytes()
    disc=Disc(args.gdi.resolve())
    if args.ut_bba or (args.modem and sha(disc.get(disc.boot))==UT_BOOT):
        need(not args.files and not args.dreamkey_return,"UT broadband requires a stock disc without edits")
        print("Building UT broadband gameplay + RGB. Modem options and custom labels do not apply.")
        m,blob=ut_package(args.gdi)
    else:
        m=plan(disc,edits,args.modem,args.events,args.dreamkey_return)
        blob=compile_plan(m,args.label)
        verify_plan(disc,m)
    if args.manifest:
        args.manifest.write_text(json.dumps(m,indent=2))
    args.output.write_bytes(blob)
    need(args.output.read_bytes()==blob,"Output verification failed")
    print("Resident span",m["span"],"of 16384 bytes. Module reachability requires testing.")
    for r in m.get("rows",[]):
        print(r["name"],r["kinds"],"edits",sum(s["edit"] for s in r["sites"]),(r["network"] or {}).get("kind","no modem"))

if __name__=="__main__":
    main()
