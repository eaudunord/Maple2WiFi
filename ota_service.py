"""One-shot, paired LAN firmware updates. No HTTP server or firmware listing."""
import hashlib
import hmac
import os
import struct
import sys
from pathlib import Path
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

CHECK, READY = 0xffffffff, 0xfffffffe
MAX = 1016 * 1024
BASE = 0x10000000
IMAGE = 0x138
FIELDS = [(b"MAPLE-DIRECT-01",114), (b"MAPLE-LAN-CFG01",13),
          (b"MAPLE-AFO-IP-01",4), (b"MAPLE-DEBUG-01",4)]
REQUEST = struct.Struct("<4s16sII32s")


DUAL = b"M2W-DUAL1-01".ljust(135,b"\0")


# picotool partition create firmware/dual.json, first 256-byte page.
DUAL_PT = bytes.fromhex(
    "d3deffff0a0e0002008000fc020017fc011002fc0000000000000000074d61706c652041"
    "80c266fc031002fc0000000000000000074d61706c6520424802000000000100ff10000000000000793512ab"
).ljust(256,b"\0")
STOCK_HASH = "b2033b474384317b3e9279ac949f8ac15f0b2324a9fc504b66e78454813dc003"


def dual_application(raw):
    """Check every USB destination. Only the A application is eligible for OTA."""
    if len(raw)%512 or hashlib.sha256(raw[:512]).hexdigest()!=(
            "beba6c28ea1a9d1bb050c7870c039077e6b5a2a0d77d3b4d2d9c2b52bc5c585f"):
        raise ValueError("Invalid UF2 workaround page")
    count=len(raw)//512-1
    # A baseline installer ends at the preference sectors. Private bundles
    # also carry the reviewed stock payload. Validate every block below.
    bundled=struct.unpack_from("<I",raw,len(raw)-512+12)[0]>=BASE+0x340000
    pages=count-1-48-(2677 if bundled else 0)
    if not 16<pages<=732*4:
        raise ValueError("Invalid dual application length")
    i=0
    def segment(base,blocks):
        nonlocal i
        data=bytearray()
        for j in range(blocks):
            pos=(i+1)*512
            if struct.unpack_from("<8I",raw,pos)!=(
                    0x0a324655,0x9e5d5157,8192,BASE+base+j*256,256,i,count,0xe48bff57
                    ) or raw[pos+508:pos+512]!=b"0o\xb1\x0a":
                raise ValueError("Invalid dual-boot segment")
            data.extend(raw[pos+32:pos+288])
            i+=1
        return data
    if segment(0,1)!=DUAL_PT:
        raise ValueError("Wrong partition table")
    app=segment(8192,pages)
    if segment(0x280000,16)!=bytes(4096) or segment(0x338000,32)!=bytes(8192):
        raise ValueError("Invalid reset sectors")
    if bundled and hashlib.sha256(segment(0x340000,2677)).hexdigest()!=STOCK_HASH:
        raise ValueError("Wrong Pico2Maple image")
    if (struct.unpack_from("<4I",app,IMAGE)!=(0xffffded3,0x10210142,0x248,0x10000)
            or app.count(b"M2W-OTA-01\0")!=1 or app.count(b"M2W-DUAL1-01\0")!=1
            or b"M2W-SDCFG-01\0" in app):
        raise ValueError("Wrong dual-boot firmware")
    app[IMAGE+7]|=0x80
    return app,DUAL


def parse(raw):
    """Validate paired UF2, extracting only the application from a USB installer."""
    if raw[544:800]==DUAL_PT:
        return dual_application(raw)
    if not raw or len(raw) % 512 or len(raw) > MAX * 2 + 1024:
        raise ValueError("Invalid UF2 size")
    data = bytearray()
    installer = False
    for pos in range(0, len(raw), 512):
        a,b,flags,addr,n,i,count,family = struct.unpack_from("<8I", raw, pos)
        if (a,b,n) != (0x0a324655,0x9e5d5157,256) or raw[pos+508:pos+512]!=b"0o\xb1\x0a":
            raise ValueError("Invalid UF2 block")
        if not pos and family==0xe48bff57 and addr==0x10ffff00:
            continue  # picotool RP2350-E10 workaround, not application data
        if pos==512 and family==0xe48bff57 and addr==BASE and i==0 and count*512==len(raw)-512:
            installer=True
            continue
        if (family != (0xe48bff57 if installer else 0xe48bff59)
                or addr != BASE+(8192 if installer else 0)+len(data)
                or i!=len(data)//256+installer or flags!=0x2000
                or count*512 != len(raw)-(pos-i*512)):
            raise ValueError("Expected a contiguous RP2350 Arm application")
        data.extend(raw[pos+32:pos+288])
    if not 4096 < len(data) <= MAX or struct.unpack_from("<4I",data,IMAGE)!=(
            0xffffded3,0x10210142 if installer else 0x90210142,0x248,0x10000):
        raise ValueError("Expected trial firmware with layout version 1")
    data[IMAGE+7] |= 0x80  # Always require a trial boot over the network.
    if data.count(b"M2W-OTA-01\0")!=1:
        raise ValueError("Wrong firmware or OTA layout")
    if b"M2W-DUAL1-01\0" in data:
        if data.count(b"M2W-DUAL1-01\0")!=1 or b"M2W-SDCFG-01\0" in data or len(data)>732*1024:
            raise ValueError("Invalid dual-boot application")
        return data,DUAL
    if data.count(b"M2W-SDCFG-01\0")==1:
        return data,b"M2W-SDCFG-01".ljust(135,b"\0")
    settings = bytearray()
    for marker,n in FIELDS:
        marker=marker.ljust(16,b"\0")
        if data.count(marker)!=1:
            raise ValueError("Missing or duplicate configuration field")
        start=data.index(marker)+16
        settings.extend(data[start:start+n])
    if len(settings)!=135 or not settings[0] or settings[-4:]==bytes(4):
        raise ValueError("Configure network and debug server before updating")
    return data, bytes(settings)


def queue(path):
    path=path.resolve(strict=True)
    if path.suffix.lower()!=".uf2":
        raise ValueError("Select a configured application UF2")
    raw=path.read_bytes()
    parse(raw)
    request=path.with_name("ota-request")
    tmp=request.with_suffix(".tmp")
    tmp.write_text(hashlib.sha256(raw).hexdigest()+"\n"+path.name, encoding="utf-8")
    os.replace(tmp,request)


class Firmware:
    def __init__(self, folder, key):
        self.folder=Path(folder)
        self.key=key
        self.request=self.folder/"ota-request"
        self.token=None
        self.completed=None
        self.last_boot=None

    def reply(self, packet, log=print):
        if len(packet)!=REQUEST.size+32:
            return
        head=packet[:-32]
        magic,nonce,version,index,digest=REQUEST.unpack(head)
        if magic!=b"MFW1" or not 0x10000<=version<0xffffffff:
            return
        if self.completed and packet==self.completed[0]:
            return self.completed[1]
        if not self.request.exists():
            return
        token=self.request.read_bytes()
        if self.token!=(token,version):
            expected,name=token.decode("utf-8").splitlines()
            path=(self.folder/name).resolve(strict=True)
            if path.parent!=self.folder.resolve() or path.suffix.lower()!=".uf2":
                raise ValueError("Invalid firmware filename")
            raw=path.read_bytes()
            if hashlib.sha256(raw).hexdigest()!=expected:
                raise ValueError("Queued file changed. Queue it again.")
            data,settings=parse(raw)
            if self.key not in data and settings not in (DUAL,b"M2W-SDCFG-01".ljust(135,b"\0")):
                raise ValueError("Firmware belongs to a different pairing")
            self.auth=hmac.digest(self.key,b"MFW1 request"+settings,"sha256")
            self.cipher=AESGCM(hmac.digest(self.key,b"MFW1 content"+settings,"sha256"))
            struct.pack_into("<I",data,IMAGE+12,version+1)
            self.image=bytes(data)
            self.digest=hashlib.sha256(data).digest()
            self.token=token,version
            log(f"OTA queued {name}, {len(data)} bytes")
        if not hmac.compare_digest(packet[-32:],hmac.digest(self.auth,head,"sha256")):
            if self.last_boot!=nonce:
                log("OTA refused. Check paired key and network settings.")
                self.last_boot=nonce
            return
        if index==CHECK and digest==bytes(32):
            body=struct.pack("<I",len(self.image))+self.digest
            log(f"Offering OTA version {version+1} to idle Pico")
        elif digest!=self.digest:
            return
        elif index==READY:
            body=digest
        elif index*1024<len(self.image):
            body=self.image[index*1024:(index+1)*1024]
        else:
            return
        iv=os.urandom(12)
        out=b"MFR1"+iv+self.cipher.encrypt(iv,body,head)
        if index==READY:
            if self.request.read_bytes()!=token:
                return
            self.request.unlink()
            self.completed=packet,out
            self.token=None
            log("Pico verified firmware. Queue consumed. Awaiting trial boot.")
        return out


if __name__=="__main__":
    try:
        queue(Path(sys.argv[1]))
        print("Queued for the paired server. Leave the Pico idle until it reboots.")
    except (OSError,ValueError,IndexError) as exc:
        sys.exit(f"Cannot queue firmware: {exc}")
