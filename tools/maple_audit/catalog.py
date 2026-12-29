"""Bind a timing screen to exact local packages and stock images."""
from pathlib import Path
import json
import sys
import argparse

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from compat_scan import Disc, MAX, executable, sha, screen

def inspect(disc, package, cache=None):
    b=disc.get(disc.boot)
    identity=sha(disc.read(45000,32768)+b)
    if package[16:48].hex()!=identity:
        raise ValueError("Wrong image for this package")
    if cache is None: cache={}
    modules={}
    total=0
    for name,(_,size) in disc.files.items():
        if name!=disc.boot and not (executable(name) and 16384<=size<=MAX):
            continue
        data=b if name==disc.boot else disc.get(name)
        h=sha(data)
        if h not in cache: cache[h]=screen(data)
        row=cache[h]
        total+=1
        if name==disc.boot or row['drivers'] or row['reads'] or row['writes']:
            modules[name]=dict(sha256=h,**row)
    return dict(disc=identity,package=sha(package),boot=disc.boot,screened=total,
                modules=modules,flycast="pending",hardware="pending")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("packages",type=Path)
    parser.add_argument("images",type=Path,help="Private JSON mapping package stem to local GDI")
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    images=json.loads(args.images.read_text(encoding="utf-8-sig"))
    rows={}
    cache={}
    for path in sorted(args.packages.glob("*.m2w")):
        disc=Disc(Path(images[path.stem]))
        rows[path.stem]=inspect(disc,path.read_bytes(),cache)
        print(path.stem,rows[path.stem]["screened"],flush=True)
    if not rows: parser.error("Empty package directory")
    args.output.write_text(json.dumps(rows,indent=2),encoding="utf-8")

if __name__=="__main__":
    main()
