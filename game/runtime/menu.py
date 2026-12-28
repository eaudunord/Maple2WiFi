"""Private single-game test slot using the original AFO openMenu build."""
from pathlib import Path
import struct,subprocess,sys
src,loader,dest=map(Path,sys.argv[1:])
sp=Path(__file__).resolve().parents[1]/"live/menu.py"
subprocess.run([sys.executable,sp,src,loader,dest],check=True)
head=bytearray((dest/"track03.iso").read_bytes())
with (dest/"track05.iso").open("r+b") as f:
    for name,pairs in [
        (b"1ST_READ.BIN;1",[(b"MK51171",b"MK51037"),(b"MK-51171",b"MK-51037")]),
        (b"OPENMENU.INI;1",[(b"MK51171",b"MK51037"),(b"Alien Front Online",b"Daytona USA"),
                             (b"20010625",b"20010214"),(b"V1.000",b"V1.004")])]:
        pos=head.index(name)-33
        lba,size=struct.unpack_from("<I4xI",head,pos+2)
        start=(lba-428324)*2048
        f.seek(start)
        data=f.read(size)
        for old,new in pairs:
            if data.count(old)!=1:raise ValueError("Unexpected menu")
            data=data.replace(old,new)
        if len(data)>size:raise ValueError("Extent overflow")
        f.seek(start)
        f.write(data.ljust(size,b"\0"))
        f.seek(start)
        if f.read(len(data))!=data:raise IOError("Readback")
        struct.pack_into("<I",head,pos+10,len(data))
        struct.pack_into(">I",head,pos+14,len(data))
(dest/"track03.iso").write_bytes(head)
