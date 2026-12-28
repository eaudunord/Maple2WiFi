"""Checks for an isolated Flycast Debug session. Use trusted local builds only."""
import hashlib
import json
from pathlib import Path
import struct
import zlib

from flycast_trials import send

BASE = 0x8c004000
APP = 0x8c010000


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


class Trial:
    def __init__(self, g, package, manifest):
        self.g = g
        self.m = m = json.loads(Path(manifest).read_text())
        self.sy = m["symbols"]
        data = Path(package).read_bytes()
        magic, size, length, entry, source, digest = struct.unpack_from("<4sIII32s32s", data)
        self.payload = data[128:]
        row = m["rows"][0]
        require(magic==b"MRL1" and size==row["size"] and length==len(data)
                and source.hex()==m["source"] and digest.hex()==m["payload_sha256"]
                and hashlib.sha256(self.payload).digest()==digest, "Wrong package or manifest")
        require(0<=entry<len(self.payload)<=m["span"]<=16384 and entry%2==0
                and BASE+entry==self.sy["_first"]
                and BASE<=self.sy["_report"]<=BASE+len(self.payload)-64, "Resident bounds")
        self.guard = hashlib.shake_256(b"reload").digest(16384-m["span"])

    def install(self, go, *, bios=False):
        if bios:
            # Earlier BIOS work also uses the application range. Wait for IP
            # execution and the expected startup literal before hashing RAM.
            for _ in range(80):
                go(.25)
                if (0x8c008000 <= (self.g.pc() & ~0x20000000) <= APP and
                        int.from_bytes(self.g.read(APP+44,4),"little")==self.m["rows"][0]["entry"]):
                    break
            else:
                raise RuntimeError("Missed IP bootstrap")
        else:
            go(.75)
        row = self.m["rows"][0]
        require(0x8c008000<=(self.g.pc() & ~0x20000000)<=APP, "Missed IP bootstrap")
        require(hashlib.sha256(self.g.read(APP,row["size"])).hexdigest()==row["sha256"],
                "Unexpected boot executable")
        send(self.g, BASE, self.payload.ljust(self.m["span"],b"\0")+self.guard)
        send(self.g, APP+44, struct.pack("<I",self.sy["_first"]))

    def report(self):
        return struct.unpack("<16I",self.g.read(self.sy["_report"],64))

    def verify(self, module, bindings=None):
        r = self.report()
        require(r[0]==0x524c4431 and 1<=r[2]<=len(self.m["rows"]) and not r[8],
                f"Missing or rejected binding {r}")
        item = self.m["rows"][r[2]-1]
        require(item["name"]==module and item["crc"]==r[7], "Wrong executable")
        require(bindings is None or r[9]==bindings, "Wrong transition count")
        end = self.sy["_report"]-BASE
        require(self.g.read(BASE,end)==self.payload[:end], "Resident code changed")
        if self.guard:
            require(self.g.read(BASE+self.m["span"],len(self.guard))==self.guard,
                    "Unused low RAM changed")
        for site in item["sites"]:
            v = site["value"]
            value = bytes.fromhex(v) if site["edit"] else struct.pack(
                "<I",self.sy["_"+v] if isinstance(v,str) else v)
            address = APP+site["offset"]
            require(self.g.read(address,len(value))==value, f"Lost write at {address:#x}")
        if item["network"]:
            require(r[13]>0, "No Maple list callbacks yet")
        return r

    def check(self, g, m, module):
        """Adapter for flycast_trials switch tests that use binding count at index 6."""
        require(g is self.g and m==self.m, "Mixed emulator trials")
        r = self.verify(module)
        return (*r[:6],r[9],*r[7:])


    def reject_staged(self, until, module, offset):
        """Interrupt GINSU in a disposable trial. Stop the emulator afterward."""
        g = self.g
        row = next(r for r in self.m["rows"] if r["name"]==module)
        require(256<=offset<row["size"], "Change a byte outside the prefix")
        until(self.sy["_transfer"],15)
        require(g.pc()==self.sy["_transfer"], "Transfer callback not reached")
        code = struct.unpack_from("<I",bytes.fromhex(g.cmd("g")),16)[0]
        require(APP+8192<=code<=0x8d000000-244 and not code%4 and
                zlib.crc32(g.read(code,244))==0xa0fc2827, "Unexpected transfer code")
        src,sectors = struct.unpack("<II",g.read(code-8192+16,8))
        require(APP<=src and not src%4 and src+sectors*2048<=code-8192 and
                sectors==(row["size"]+2047)//2048, "Unexpected transfer range")
        raw = g.read(src,row["size"])
        require(hashlib.sha256(raw).hexdigest()==row["sha256"], "Wrong staged executable")
        original = self.report()
        change = bytes([raw[offset]^1])
        send(g,src+offset,change)
        # A software breakpoint in the transfer code would change its CRC.
        # Wait until the resident has validated it before placing that trap.
        until(self.sy["_bind"],4)
        require(g.pc()==self.sy["_bind"],"Transfer program validation failed")
        until(code,12)
        require(g.pc()==code,"Missing continuation")
        r = self.report()
        require(r[1]==original[1]+1 and r[2]==0 and r[8]==original[8]+1 and
                r[9]==original[9], f"Expected one rejected binding {original} -> {r}")
        require(g.read(src,len(raw))==raw[:offset]+change+raw[offset+1:],
                "Rejected module was modified")
        return r
