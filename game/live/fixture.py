"""Private Flycast test only. Never write the resulting raw sectors to a disc."""
import hashlib
from pathlib import Path
import shutil
import struct
import sys
import zlib

gdi, loader, dest = map(Path,sys.argv[1:])
boot = loader.read_bytes()
if not 0<len(boot)<262144:
    raise ValueError("Unexpected loader size")
if "5 479178 4 2352 track05.bin 0" not in gdi.read_text():
    raise ValueError("Expected original five-track layout")
dest.mkdir(parents=True,exist_ok=False)
shutil.copyfile(gdi,dest/"test.gdi")
for name in ("track01.bin","track02.raw","track03.bin","track04.raw","track05.bin"):
    shutil.copyfile(gdi.parent/name,dest/name)

def get(f,sector,size):
    f.seek(sector*2352)
    return b"".join(f.read(2352)[16:2064] for _ in range((size+2047)//2048))[:size]

def put(f,sector,data):
    for pos in range(0,len(data),2048):
        f.seek((sector+pos//2048)*2352+16)
        f.write(data[pos:pos+2048])
    if get(f,sector,len(data))!=data:
        raise IOError("Sector readback")

def pair(n):
    return struct.pack("<I",n)+struct.pack(">I",n)

with (dest/"track03.bin").open("r+b") as low, (dest/"track05.bin").open("r+b") as high:
    game=get(high,547873-479178,2307169)
    if hashlib.sha256(game).hexdigest()!="d64999653917c570be5164a1c82e113f527f5886b8240924a14c65287d22ef1b":
        raise ValueError("Unexpected AFO revision")
    first=get(low,20,2048)
    last=get(low,26,2048)
    if (zlib.crc32(get(low,0,32768))!=0xd59a3ff5
        or first[101:115]!=b"1ST_READ.BIN;1" or any(last[1358:])
        or first[1988]!=44 or any(get(low,32,len(game)))):
        raise ValueError("Unexpected disc layout")
    record=bytearray(first[68:116])
    record[10:18]=pair(len(boot))
    original=bytearray(first[68:1988])
    original[2:10]=pair(45032)
    original[33:45]=b"2ND_READ.BIN"
    put(low,20,first[:68]+record+original+bytes(12))
    put(low,26,last[:1358]+first[1988:2032]+last[1402:])
    put(low,32,game)
    put(high,547873-479178,boot)
