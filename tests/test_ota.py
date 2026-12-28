"""Host-only functional integration with the firmware state machine."""
import os
import struct
import subprocess
import sys
from pathlib import Path

from ota_service import Firmware, parse, queue, REQUEST, READY, CHECK, FIELDS, IMAGE


def fixture(key):
    data=bytearray(os.urandom(12544))
    struct.pack_into("<4I",data,IMAGE,0xffffded3,0x90210142,0x248,0x10000)
    data[500:511]=b"M2W-OTA-01\0"
    data[600:632]=key
    for i,(tag,n) in enumerate(FIELDS):
        start=800+i*200
        data[start:start+16+n]=tag.ljust(16,b"\0")+bytes([1])*n
    out=bytearray()
    for i in range(len(data)//256):
        out.extend(struct.pack("<8I",0x0a324655,0x9e5d5157,8192,0x10000000+256*i,
                               256,i,len(data)//256,0xe48bff59))
        out.extend(data[i*256:i*256+256]+bytes(220)+b"0o\xb1\x0a")
    return out


def run(exe,raw,key,slot,mode):
    target=Path("test.uf2")
    target.write_bytes(raw)
    queue(target)
    image,settings=parse(raw)
    server=Firmware(Path.cwd(),key)
    child=subprocess.Popen([exe,str(slot)],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
    try:
        child.stdin.write(key+settings)
        injected=set()
        for _ in range(2000):
            child.stdin.flush()
            req=child.stdout.read(92)
            if len(req)<92:
                assert req==(b"BOOT\n" if mode=="ok" else b"ABORT\n"),req[:6]
                assert child.wait(timeout=3)==0
                assert server.request.exists()==(mode!="ok")
                print("OTA",slot,mode,len(image),"passed")
                return
            index=REQUEST.unpack(req[:-32])[3]
            assert not server.reply(req[:-1]+bytes([req[-1]^1]))
            reply=server.reply(req,lambda line:None)
            assert reply
            if index not in injected:
                injected.add(index)
                if index==1:
                    reply=reply[:-1]+bytes([reply[-1]^1])
                if index==2:
                    child.stdin.write(struct.pack("<I",0))
                    continue
                if index==8 and mode!="ok":
                    child.stdin.write(struct.pack("<I",1 if mode=="busy" else 2))
                    continue
                if index==READY:
                    assert not server.request.exists()
                    child.stdin.write(struct.pack("<I",0))
                    continue
            child.stdin.write(struct.pack("<I",len(reply))+reply)
        raise AssertionError("transfer did not terminate")
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()


if __name__=="__main__":
    key=os.urandom(32)
    raw=fixture(key)
    if os.environ.get("M2W_SD_CONFIG")=="1":
        raw=raw.replace(key,bytes(32)).replace(b"MAPLE-DIRECT-01",b"M2W-SDCFG-01".ljust(15,b"\0"))
    if os.environ.get("M2W_DUAL_BOOT")=="1":
        raw=raw.replace(b"M2W-SDCFG-01",b"M2W-DUAL1-01")
    for mode in ["busy","corrupt","ok"]:
        run(sys.argv[1],raw,key,0,mode)
    run(sys.argv[1],raw,key,1,"ok")
    if len(sys.argv)>2:
        key=Path(sys.argv[2]).read_bytes()
        for slot,name in enumerate(sys.argv[3:]):
            run(sys.argv[1],Path(name).read_bytes(),key,slot,"ok")
