"""Capture paired stock runs using one offline, instrumented Flycast executable."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import time
from catalog import Disc, sha
from report import parse

def run(exe,disc,log,warm,width,timeout,control):
    # Never reuse a previous trace if this invocation fails.
    tmp=log.with_suffix(".partial")
    if tmp.exists(): raise ValueError("Review the incomplete capture first: "+str(tmp))
    env=dict(os.environ,M2W_DMA_LOG=str(tmp),M2W_DMA_WARM=str(warm),
             M2W_DMA_WINDOW=str(width),M2W_DMA_CONTROL=str(int(control)))
    with subprocess.Popen([str(exe),str(disc)],cwd=exe.parent,env=env) as proc:
        try:
            limit=time.monotonic()+timeout
            while True:
                if tmp.is_file() and tmp.stat().st_size:
                    with tmp.open("rb") as f:
                        f.seek(max(0,tmp.stat().st_size-256))
                        if b"\nend," in f.read(): break
                if proc.poll() is not None or time.monotonic()>limit:
                    raise RuntimeError("Capture stopped before end of sweep: "+str(log))
                time.sleep(.2)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try: proc.wait(5)
                except subprocess.TimeoutExpired: proc.kill()
    parse(tmp,control)
    tmp.replace(log)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("flycast",type=Path,help="Disposable offline test instance only")
    p.add_argument("catalog",type=Path)
    p.add_argument("images",type=Path)
    p.add_argument("logs",type=Path)
    p.add_argument("--warm",type=int,default=15)
    p.add_argument("--window",type=int,default=18)
    p.add_argument("--timeout",type=float,default=90)
    p.add_argument("--target",action="append")
    a=p.parse_args()
    if not 1<=a.warm<=3600 or not 1<=a.window<=3600 or a.timeout<=0:
        p.error("Invalid sweep settings")
    exe=a.flycast.resolve(strict=True)
    catalog=json.loads(a.catalog.read_text(encoding="utf-8"))
    images=json.loads(a.images.read_text(encoding="utf-8-sig"))
    a.logs.mkdir(parents=True,exist_ok=True)
    for name in a.target or sorted(catalog):
        if not re.fullmatch("[A-Za-z0-9_-]+",name): p.error("Invalid package stem")
        path=Path(images[name]).resolve(strict=True)
        disc=Disc(path)
        identity=sha(disc.read(45000,32768)+disc.get(disc.boot))
        if catalog[name]["disc"]!=identity: p.error("Wrong disc for "+name)
        meta=a.logs/(name+".capture.json")
        meta.write_text(json.dumps({"disc":identity,"complete":False}))
        hashes={}
        for control in (False,True):
            log=(a.logs/(name+(".control" if control else "")+".csv")).resolve()
            print("Recording",log,flush=True)
            run(exe,path,log,a.warm,a.window,a.timeout,control)
            hashes[log.name]=sha(log.read_bytes())
        meta.write_text(json.dumps(dict(disc=identity,complete=True,files=hashes,
                                        warm=a.warm,window=a.window,emulator=sha(exe.read_bytes()))))
if __name__=="__main__":
    main()
