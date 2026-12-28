"""Make a first-install USB UF2 that can also be queued for OTA."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

from ota_service import parse, IMAGE, DUAL


def package(raw, tool="picotool"):
    image,settings=parse(raw)
    if settings==DUAL:
        from dual_boot import build
        return build(raw)
    # The initial application must boot normally without a flash-update reboot.
    app=bytearray(raw)
    offset=IMAGE+7
    pos=next(i+32+offset%256 for i in range(0,len(app),512)
             if struct.unpack_from("<I",app,i+28)[0]==0xe48bff59
             and struct.unpack_from("<I",app,i+12)[0]==0x10000000+(offset&~255))
    app[pos]&=0x7f
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        pt=folder/"pt.uf2"
        source=folder/"app.uf2"
        dest=folder/"installer.uf2"
        source.write_bytes(app)
        subprocess.run([tool,"partition","create","--quiet",
                        Path(__file__).parent/"firmware"/"ota.json",pt],check=True)
        subprocess.run([tool,"uf2","combine",pt,source,dest,"--partition","0"],check=True)
        installer=dest.read_bytes()
    if parse(installer)!=(image,settings):
        raise ValueError("Partitioned installer does not match application")
    return installer


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("configured",type=Path)
    parser.add_argument("installer",type=Path)
    parser.add_argument("--picotool",default="picotool")
    args=parser.parse_args()
    if args.configured.resolve()==args.installer.resolve():
        parser.error("Use a separate output path")
    args.installer.write_bytes(package(args.configured.read_bytes(),args.picotool))
