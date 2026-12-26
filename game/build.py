"""Build a local Quake III Arena or Alien Front Online US Maple patch from a stock BIN or raw GDI."""
import argparse
import hashlib
import json
import shlex
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
def select_game(name):
    global AFO, MEMBER, STOCK, BASE, START, END, LBA, SIZE, TRACKS, PATCH, HOOKS
    AFO = name == "afo"
    if AFO:
        MEMBER, PATCH = "1ST_READ.BIN", "AlienFrontOnline-Maple.dcp"
        STOCK = "d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b"
        BASE, START, END = 0x0c010000, 0x2306b8, 0x23164c
        LBA, SIZE, TRACKS = 547873, 2307169, 5
        HOOKS = [(0x1e4344, 0x0c1f42d2, "_dte_open"),
                 (0x1e4348, 0x0c1f441c, "_dte_close"),
                 (0x1e434c, 0x0c1f4494, "_dte_event"),
                 (0x1feb64, 0x0c2102d0, "_finalize")]
    else:
        MEMBER, PATCH = "QUAKE3/Q3_USA.BIN", "QuakeIII-Maple.dcp"
        STOCK = "42b40b4f2e94b56f16d81fbb132987a48f231a5d02962d0498e8e5a917cdd5ae"
        BASE, START, END = 0x8c010000, 0x13fd00, 0x140c94
        LBA, SIZE, TRACKS = 548308, 1316164, 20
        HOOKS = [(0x117740, 0x8c1276ce, "_dte_open"),
                 (0x117744, 0x8c127818, "_dte_close"),
                 (0x117748, 0x8c127890, "_dte_event"),
                 (0x118cb0, 0x8c12a41c, "_finalize")]


select_game("q3")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def compile_driver(work, prefix):
    def run(tool, *args):
        return subprocess.check_output([prefix + tool, *args], cwd=work)

    run("gcc", "-m4-single-only", "-ml", "-Os", "-ffreestanding", "-fno-builtin",
        *(["-DALIEN_FRONT"] if AFO else []), "-c", HERE / "maple.c", "-o", "maple.o")
    run("ld", "-m", "shlelf", f"--defsym=driver_start={BASE+START}",
        f"--defsym=driver_end={BASE+END}", "-T", HERE / "link.ld", "-o", "maple.elf", "maple.o")
    run("objcopy", "-O", "binary", "maple.elf", "maple.bin")
    (work / "disassembly.txt").write_bytes(run("objdump", "-d", "maple.elf"))
    require(not run("nm", "-u", "maple.elf"), "Unresolved symbols")
    symbols = {}
    for line in run("nm", "-n", "maple.elf").decode().splitlines():
        addr, _, name = line.split()
        symbols[name] = int(addr, 16)
    return (work / "maple.bin").read_bytes(), symbols


def patch(stock, payload, symbols):
    data = bytearray(stock)
    edits = []

    def edit(offset, before, after):
        require(len(before) == len(after) and data[offset:offset+len(before)] == before,
                f"Unexpected original bytes at {offset:#x}")
        data[offset:offset+len(after)] = after
        edits.append(dict(offset=hex(offset), address=hex(BASE+offset),
                          before=before.hex(), after=after.hex()))

    if AFO:
        # Select the internal DTE path only. Skip the external SCIF probe.
        edit(0x10c, bytes.fromhex("0fe5"), bytes.fromhex("08e5"))
    else:
        edit(0x42794, bytes.fromhex("0389"), bytes.fromhex("0900"))
        edit(0x42798, bytes.fromhex("01e3"), bytes.fromhex("00e3"))
    for offset, old, name in HOOKS:
        addr = symbols[name]
        require(BASE+START <= addr < BASE+START+len(payload) and addr % 2 == 0, name)
        edit(offset, struct.pack("<I", old), struct.pack("<I", addr))
    require(0 < len(payload) <= END-START, "Driver exceeds reserved space")
    edit(START, stock[START:END], payload.ljust(END-START, b"\0"))
    return bytes(data), edits


def tracks(gdi):
    lines = gdi.read_text().splitlines()
    require(int(lines[0]) == len(lines)-1 == TRACKS, f"Expected the US {TRACKS}-track layout")
    result = []
    names = set()
    for row in lines[1:]:
        num, lba, kind, size, name, offset = shlex.split(row)
        path = gdi.parent / name
        require(path.name == name and path.is_file() and not path.is_symlink()
                and path.resolve().parent == gdi.parent.resolve()
                and name.casefold() not in names and name.casefold() != "disc.gdi",
                "Expected distinct track files beside the GDI")
        names.add(name.casefold())
        require(int(num) == len(result)+1 and int(size) == 2352 and int(offset) == 0,
                "Only raw tracks with zero offsets are supported")
        result.append((int(lba), int(kind), path))
    return result


def read(ts, lba, size):
    start, kind, path = next(t for t in reversed(ts) if lba >= t[0])
    require(kind == 4, "Expected data track")
    with path.open("rb") as f:
        f.seek((lba-start)*2352)
        raw = f.read(((size+2047)//2048)*2352)
    data = b"".join(raw[i+16:i+2064] for i in range(0, len(raw), 2352))[:size]
    require(len(data) == size, "Short read")
    return data


def inventory(ts):
    pvd = read(ts, 45016, 2048)
    require(pvd[1:6] == b"CD001", "Missing ISO descriptor")
    entries = {}

    def walk(path, rec):
        lba = struct.unpack_from("<I", rec, 2)[0]
        size = struct.unpack_from("<I", rec, 10)[0]
        blob = read(ts, lba, size)
        if not rec[25] & 2:
            entries[path] = [lba, size, sha(blob)]
            return
        i = 0
        while i < size:
            if not blob[i]:
                i = (i//2048+1)*2048
                continue
            entry = blob[i:i+blob[i]]
            i += len(entry)
            name = entry[33:33+entry[32]]
            if name not in (b"\0", b"\1"):
                walk(path + ("/" if path else "") + name.decode("ascii").split(";")[0], entry)

    walk("", pvd[156:])
    return entries


def rebuild(gdi, ts, files, work, stock, data, edcre):
    out = work / "disc"
    out.mkdir()  # Never patch an existing output or input in place.
    for _, _, path in ts:
        shutil.copyfile(path, out/path.name)
    desc = out/"disc.gdi"
    shutil.copyfile(gdi, desc)
    require(desc.read_bytes() == gdi.read_bytes(), "Descriptor mismatch")
    dest = tracks(desc)
    lba = files[MEMBER][0]
    changed = {}
    for i in sorted({i//2048 for i, (x, y) in enumerate(zip(stock, data)) if x != y}):
        pos = (lba+i-ts[-1][0])*2352
        with ts[-1][2].open("rb") as f:
            f.seek(pos)
            sector = bytearray(f.read(2352))
        require(sector[15] == 1, "Expected Mode 1")
        chunk = data[i*2048:(i+1)*2048]
        sector[16:16+len(chunk)] = chunk
        tmp = work/"sector.bin"
        tmp.write_bytes(sector)
        subprocess.check_output([edcre, "-k", tmp])
        fixed = tmp.read_bytes()
        require(len(fixed) == 2352 and fixed[:2064] == sector[:2064], "EDCRE changed payload")
        subprocess.check_output([edcre, "-k", tmp])
        require(tmp.read_bytes() == fixed, "Unstable EDC/ECC")
        changed[pos] = fixed
        with dest[-1][2].open("r+b") as f:
            f.seek(pos)
            f.write(fixed)

    for j, (src, dst) in enumerate(zip(ts, dest)):
        with src[2].open("rb") as f, dst[2].open("rb") as g:
            while True:
                pos = f.tell()
                buf = bytearray(f.read(2352*2048))
                if not buf:
                    break
                if j == TRACKS-1:
                    for a, sector in changed.items():
                        if pos <= a < pos+len(buf):
                            buf[a-pos:a-pos+2352] = sector
                require(g.read(len(buf)) == buf, f"Track {j+1} mismatch near {pos}")
            require(not g.read(1), "Unexpected trailing data")
    require(read(dest, lba, len(data)) == data, "Disc executable mismatch")
    files[MEMBER][2] = sha(data)
    require(inventory(dest) == files, "Disc inventory mismatch")
    (work/"files.json").write_text(json.dumps(files, indent=2))
    return dict(changed_lbas=[p//2352+ts[-1][0] for p in changed],
                files=len(files), raw_tracks_verified=len(ts))


def write_delta(work, stock, data, tool):
    """Ship only a VCDIFF payload, without xdelta's path-bearing app header."""
    archive = work / PATCH
    member = MEMBER + ".xdelta"
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        original = Path(tmp) / "stock.bin"
        original.write_bytes(stock)
        delta = Path(tmp) / "change.xdelta"
        subprocess.run([tool, "-e", "-A", "-S", "none", "-s", original,
                        work / Path(MEMBER).name, delta], check=True)
        encoded = delta.read_bytes()
        require(encoded.startswith(bytes.fromhex("d6c3c40000")), "Unexpected VCDIFF header")
        require(len(encoded) < 8192, "Delta larger than expected for this driver")
        with zipfile.ZipFile(archive, "w") as z:
            z.writestr(zipfile.ZipInfo(member), encoded, compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(archive) as z:
            require(z.namelist() == [member], "Unexpected DCP members")
            delta.write_bytes(z.read(member))
        decoded = Path(tmp) / "decoded.bin"
        subprocess.run([tool, "-d", "-s", original, delta, decoded], check=True)
        require(decoded.read_bytes() == data, "DCP decode mismatch")
    return sha(archive.read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Original game executable or US GDI")
    parser.add_argument("--game", choices=("q3", "afo"), default="q3")
    parser.add_argument("--out", type=Path, default=HERE.parent/"build"/"game")
    parser.add_argument("--prefix", default="sh-elf-", help="SH toolchain prefix")
    parser.add_argument("--edcre", default="edcre", help="EDCRE executable for GDI mode")
    parser.add_argument("--xdelta3", default="xdelta3", help="xdelta3 executable for DCP creation")
    parser.add_argument("--no-dcp", action="store_true", help="Skip delta packaging and its xdelta3 dependency")
    args = parser.parse_args()
    select_game(args.game)
    src = args.source.resolve()
    is_disc = src.suffix.lower() == ".gdi"
    if is_disc:
        ts = tracks(src)
        files = inventory(ts)
        require(files.get(MEMBER) == [LBA, SIZE, STOCK], "Unsupported disc revision")
        stock = read(ts, LBA, SIZE)
        require(shutil.which(args.edcre), "EDCRE required for GDI output")
    else:
        stock = src.read_bytes()
    require(sha(stock) == STOCK, "Expected the unmodified US executable for the selected game")
    if not args.no_dcp:
        require(shutil.which(args.xdelta3), "Install xdelta3 or specify --no-dcp")
    work = args.out.resolve()
    require(not work.exists() or not any(work.iterdir()), "Choose a new or empty --out directory")
    work.mkdir(parents=True, exist_ok=True)
    payload, symbols = compile_driver(work, args.prefix)
    data, edits = patch(stock, payload, symbols)
    (work/Path(MEMBER).name).write_bytes(data)
    require((work/Path(MEMBER).name).read_bytes() == data, "Executable readback mismatch")
    report = dict(stock=sha(stock), output=sha(data), symbols=symbols, changes=edits)
    if not args.no_dcp:
        report["dcp_sha256"] = write_delta(work, stock, data, args.xdelta3)
    if is_disc:
        report.update(rebuild(src, ts, files, work, stock, data, args.edcre))
    (work/"qa.json").write_text(json.dumps(report, indent=2))
    print(work, sha(data))


if __name__ == "__main__":
    main()
