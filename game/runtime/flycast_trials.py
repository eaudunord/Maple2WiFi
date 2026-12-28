"""Helpers for the private, isolated Flycast debug harness. No device writes.
Pass the existing Debug object, timed resume and breakpoint helpers. Stop the
emulator after a test. These helpers modify simulated RAM and CPU registers.
"""
import json
from pathlib import Path
import struct
import hashlib
import zlib


def send(g,addr,b):
    for i in range(0,len(b),512):
        g.write(addr+i,b[i:i+512])
    if g.read(addr,len(b))!=b:
        raise RuntimeError("Flycast readback mismatch")


def jump(g,addr):
    registers=bytearray.fromhex(g.cmd("g"))
    struct.pack_into("<I",registers,64,addr)
    if g.cmd("G"+registers.hex())!="OK":
        raise RuntimeError("Flycast PC write failed")


def start(g,go,until,directory,*,bootstrap=False):
    d=Path(directory)
    m=json.loads((d/"port.json").read_text())
    data=(d/"port.bin").read_bytes()
    if len(data)>5120 or hashlib.sha256(data).hexdigest()!=m["resident_sha256"]:
        raise ValueError("resident mismatch")
    go(.75)
    entry=int.from_bytes(g.read(0x8c01002c,4),"little")
    primary=m["1ST_READ.BIN"]
    expected=0x8c016aa0 if "UTDC.BIN" in m else 0x8c22eca0
    if entry!=expected or entry!=m["primary_entry"]:
        raise ValueError("unexpected startup")
    if bootstrap:
        if not 0x8c008000<=g.pc()<0x8c010000:
            raise RuntimeError("missed IP bootstrap")
        if hashlib.sha256(g.read(0x8c010000,primary["profile"][1])).hexdigest()!=primary["sha256"]:
            raise ValueError("wrong primary executable")
        send(g,0x8c00c400,data.ljust(5120,b"\0"))
        send(g,0x8c01002c,struct.pack("<I",m["entry"]))
        return m
    until(entry,6)
    if g.pc()!=entry or hashlib.sha256(g.read(0x8c010000,primary["profile"][1])).hexdigest()!=primary["sha256"]:
        raise ValueError("wrong executable or breakpoint")
    send(g,0x8c00c400,data.ljust(5120,b"\0"))
    jump(g,m["entry"])
    return m


def report(g,m):
    r=struct.unpack("<12I",g.read(m["symbols"]["_report"],48))
    if r[0]!=0x4d325732:
        raise RuntimeError("resident overwritten")
    return r


def check(g,m,module):
    r=report(g,m)
    row=m[module]["profile"]
    if r[1]!=row[0] or r[2]!=row[2] or not r[4]:
        raise RuntimeError("module or Maple callback missing")
    for offset,name in ((row[4],"_opened"),(row[5]-5996,"_final")):
        if int.from_bytes(g.read(0x8c010000+offset,4),"little")!=m["symbols"][name]:
            raise RuntimeError("binding lost")
    return r


def ut_browser(g,go,m,account,until=None):
    check(g,m,"UTDC.BIN")
    for _ in range(16):
        r=struct.unpack_from("<23I",bytes.fromhex(g.cmd("g")))
        if r[22]&0x100000f0==0 and r[16]>0x8c010000:
            break
        if until and r[16]==0x8c00fa00 and 0x8c010000<=r[17]<0x8d000000:
            until(r[17],2)
        else:
            go(.2)
    else:
        raise RuntimeError("game thread unavailable")
    send(g,0x8c218a90,struct.pack("<I",int(account)))
    jump(g,0x8c05b290)
    go(8)
    go(15)
    return check(g,m,"2_ACC.BIN" if account else "2_DP.BIN")


def ut_return(g,go,until,m):
    """Forced PlanetWeb exit in a disposable emulator. Bypasses UI and setup."""
    before=check(g,m,"2_DP.BIN")
    def word(addr):
        return int.from_bytes(g.read(addr,4),"little")
    if word(0x8c014dbc)!=m["symbols"]["_low_jump"]:
        raise RuntimeError("MAIGO jump missing")
    if not word(0x8c149224):
        regs=bytearray.fromhex(g.cmd("g"))
        struct.pack_into("<I",regs,88,0x60000100)
        if g.cmd("G"+regs.hex())!="OK":
            raise RuntimeError("debug register write")
        jump(g,0x8c014a86)
        until(0x8c014af8,7)
        if g.pc()!=0x8c014af8:
            raise RuntimeError("MAIGO load timeout")
    ptr=word(0x8c149220)
    if (word(0x8c149224)!=14856 or not 0x8c010000<=ptr<=0x8d000000-14856
            or zlib.crc32(g.read(ptr,14856)) not in (0xec50ef6f,0xaed9038d)):
        raise RuntimeError("unexpected MAIGO image")
    jump(g,0x8c014c10)
    go(11)
    go(12)
    after=check(g,m,"UTDC.BIN")
    if after[6]!=before[6]+2:
        raise RuntimeError("expected two more bindings")
    return after


def ps_switch(g,go,until,m,to_browser):
    """Enter the stock launcher in an isolated trial, bypassing menu input."""
    game,web="1ST_READ.BIN","2_DP.BIN"
    check(g,m,game if to_browser else web)
    for _ in range(18):
        r=struct.unpack_from("<23I",bytes.fromhex(g.cmd("g")))
        if r[16]==0x8c00fa00 and 0x8c010000<=r[17]<0x8d000000:
            until(r[17],2)
        elif not r[22]&0x100000f0 and 0x8c010000<=r[16]<0x8d000000:
            break
        else:
            go(.35)
    else:
        raise RuntimeError("no interruptible thread")
    jump(g,0x8c235810 if to_browser else 0x8c067968)
    go(10)
    go(10)
    return check(g,m,web if to_browser else game)


def rally_flow(g,go,directory):
    """Execute the single-threaded serial fixture before WinCE starts."""
    go(2)
    if g.read(0x8c0fe070,12).hex()!="224ff07f0fd10ed015140fd2" or not 0x8c008000<=g.pc()<0x8c010000:
        raise RuntimeError("expected Rally pre-boot")
    code=(Path(directory)/"ce.bin").read_bytes()
    if not 0<len(code)<65536:
        raise ValueError("fixture size")
    send(g,0x8c7ffffc,b"\xff"*4+code.ljust(65536,b"\0"))
    jump(g,0x8c800000)
    go(.5)
    result=int.from_bytes(g.read(0x8c7ffffc,4),"little")
    if result!=0xce000000:
        raise RuntimeError(f"CE flow test result {result:#x}")
    return result


def rally_relays(g,go,directory):
    # Use a fresh emulator at reset. This scratch region is only for this
    # isolated CPU test, never for a running WinCE system.
    d=Path(directory)
    go(2)
    if g.read(0x8c0fe070,12).hex()!="224ff07f0fd10ed015140fd2" or not 0x8c008000<=g.pc()<0x8c010000:
        raise RuntimeError("expected Rally pre-boot")
    base=0x8c800000
    code=(d/"relay-test.bin").read_bytes()
    send(g,base,code)
    for i,name in enumerate(json.loads((d/"rally.json").read_text())["imports"]):
        send(g,base+0x700,struct.pack("<6H",0xe411+i,0xe521+i,0xe631+i,0xe741+i,
                                    0xa000|(((64*i-0x70c)//2)&4095),9))
        jump(g,base+0x700)
        regs=bytearray.fromhex(g.cmd("g"))
        for j in range(4,8):
            struct.pack_into("<I",regs,j*4,(j-3)*16+1+i)
        dst=base+0x600+i*4
        send(g,dst,bytes.fromhex("feaf0900"))
        go(.2)
        post=bytes.fromhex(g.cmd("g"))
        if (g.pc() not in (dst,dst+2) or post[16:64]!=regs[16:64] or
                post[68:92]!=regs[68:92] or int.from_bytes(g.read(base+i*64+44,4),"little")!=1):
            raise RuntimeError(name+" relay failed")
    return len(json.loads((d/"rally.json").read_text())["imports"])


def ps_open_check(g, until, expected_open):
    """At the gameplay dispatch JSR, remove its breakpoint before calling."""
    def word(addr):
        return int.from_bytes(g.read(addr,4),"little")
    if (g.pc()!=0x8c155ca2 or word(0x8c563e78)!=expected_open or
            word(0x8c25c578)!=expected_open or word(0x8c5477b4)!=0x8c18a5dc):
        raise RuntimeError("unexpected Power Smash gameplay dispatch")
    until(0x8c155ca6,2)
    if g.pc()!=0x8c155ca6 or int.from_bytes(bytes.fromhex(g.cmd("g"))[:4],"little"):
        raise RuntimeError("Power Smash Open failed")
    status,mask=word(0x8c547810),word(0x8c547818)
    if (status,mask)!=(0x30,0xffffffff):
        raise RuntimeError(f"unexpected line status {status:#x} or event mask {mask:#x}")
    until(0x8c155cd6,2)
    if g.pc()!=0x8c155cd6:
        raise RuntimeError("Power Smash failed to return from line setup")
    return status,mask

def ps_browser_open_check(g, until, expected_open):
    """Stop at the Dream Passport JSR after selecting a link and confirming."""
    def word(addr):
        return int.from_bytes(g.read(addr,4),"little")
    if (g.pc()!=0x8c114a36 or word(word(0x8c456358))!=expected_open or
            word(0x8c2fc618)!=expected_open or word(0x8c45637c)!=0x8c180758):
        raise RuntimeError("unexpected Power Smash browser dispatch")
    until(0x8c114a3a,2)
    if g.pc()!=0x8c114a3a or int.from_bytes(bytes.fromhex(g.cmd("g"))[:4],"little"):
        raise RuntimeError("Dream Passport Open failed")
    status,mask=word(0x8c45e3b8),word(0x8c45e3c0)
    if (status,mask)!=(0x30,0xffffffff):
        raise RuntimeError(f"unexpected browser status {status:#x} or event mask {mask:#x}")
    until(0x8c114a6a,2)
    if g.pc()!=0x8c114a6a:
        raise RuntimeError("Dream Passport failed to return from line setup")
    return status,mask


def ps_slot_check(g,m,module):
    """Check the actual RAM bindings after each PS load, including returns."""
    check(g,m,module)
    sy=m["symbols"]
    identity=sy["_modem_identity"]
    latch=sy["_report"]+44
    if g.read(identity,2)!=bytes((2,16)):
        raise RuntimeError("virtual modem ID changed")
    if module=="1ST_READ.BIN":
        bindings={0x253dc4:identity,0x253978:latch,0x233108:sy["_modem_id"]}
    elif module=="2_DP.BIN":
        bindings={0x311da8:identity,0xdef58:identity,0x333d20:identity+1,
                  0x14a6ec:latch,0x31195c:latch,0x333d24:latch,
                  0x14a704:sy["_other_probe"]}
    else:
        raise ValueError(module)
    for offset,target in bindings.items():
        if int.from_bytes(g.read(0x8c010000+offset,4),"little")!=target:
            raise RuntimeError(f"slot binding lost at {offset:#x}")
