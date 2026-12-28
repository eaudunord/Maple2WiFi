"""Build an experimental Pico 2 W USB installer with optional locally supplied Pico2Maple-W firmware."""
import argparse
import hashlib
from pathlib import Path
import struct
from ota_service import parse, DUAL, IMAGE, DUAL_PT, STOCK_HASH

SOURCE_HASH = "c60ec5937ec16a1c56b86446a01d4eca4b10f66cb4ffd28ca343823b9b0bfcf6"


def relocate(raw):
    if not raw or len(raw)%512 or len(raw)>8*1024*1024:
        raise ValueError("Invalid input length")
    data=bytearray()
    for off in range(0,len(raw),512):
        a,b,flags,addr,n,i,count,fam=struct.unpack_from("<8I",raw,off)
        if (a,b,n)!=(0x0a324655,0x9e5d5157,256) or raw[off+508:off+512]!=b"0o\xb1\x0a":
            raise ValueError("Bad UF2 block")
        if fam in (0xe48bff57,0xe48bff56):
            continue  # discard absolute helper and RP2040, never copy them
        if (fam,flags,addr,i,count)!=(0xe48bff59,8192,0x10000000+len(data),len(data)//256,2677):
            raise ValueError("Unexpected RP2350 image layout")
        data.extend(raw[off+32:off+288])
    if hashlib.sha256(data).hexdigest()!=SOURCE_HASH:
        raise ValueError("Requires the standard Pico2Maple-W 2026-11-26 image")
    # Writes already use physical offsets. Reads must bypass XIP translation.
    for offset,address in ((0xa526c,0x100b9000),(0xa52ac,0x103fc000)):
        if struct.unpack_from("<I",data,offset)[0]!=address:
            raise ValueError("Unknown persistent storage pointer")
        struct.pack_into("<I",data,offset,address+0x0c000000)
    if hashlib.sha256(data).hexdigest()!=STOCK_HASH:
        raise ValueError("Relocation check failed")
    return data


def build(raw,stock=None):
    app,mode=parse(raw)
    if mode!=DUAL or struct.unpack_from("<I",raw,512+28)[0]!=0xe48bff59:
        raise ValueError("Expected raw dual-boot Maple2WiFi UF2")
    app[IMAGE+7]&=0x7f
    # Invalidate stale B, reset both selection records. Leave VMUs, profiles
    # and the top 64 KiB alone. Never forward arbitrary source UF2 blocks.
    segments=[(0,DUAL_PT),(8192,app),(0x280000,bytes(4096)),
              (0x338000,bytes(8192))]
    if stock is not None:
        segments.append((0x340000,relocate(stock)))
    count=sum(len(s)//256 for _,s in segments)
    out=bytearray(raw[:512])
    for base,segment in segments:
        for i in range(0,len(segment),256):
            out.extend(struct.pack("<8I",0x0a324655,0x9e5d5157,8192,0x10000000+base+i,
                                   256,len(out)//512-1,count,0xe48bff57))
            out.extend(segment[i:i+256]+bytes(220)+b"0o\xb1\x0a")
    if parse(out)!=parse(raw):
        raise ValueError("Installer readback mismatch")
    return bytes(out)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("application",type=Path)
    p.add_argument("pico2maple",type=Path,nargs="?",help="optional private bundle only")
    p.add_argument("output",type=Path)
    a=p.parse_args()
    if a.output.suffix.lower()!=".uf2" or a.output.resolve() in (a.application.resolve(),a.pico2maple and a.pico2maple.resolve()):
        p.error("Use a separate .uf2 output")
    blob=build(a.application.read_bytes(),a.pico2maple and a.pico2maple.read_bytes())
    a.output.write_bytes(blob)
    if a.output.read_bytes()!=blob:
        raise ValueError("Output verification failed")
    print(hashlib.sha256(blob).hexdigest(),a.output.name)


if __name__=="__main__":
    main()
