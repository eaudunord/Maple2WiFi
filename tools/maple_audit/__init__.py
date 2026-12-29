"""Conservative SH-4 Maple timing screen. All offsets are file offsets."""
import hashlib
import re
import struct

# End of each signature corresponds to the instruction following a known
# DMA start store or the return PC of the WinCE register write thunk.
SIGNATURES = {
    "Katana indexed": ("c612", 16, "f00b76b7a9c24b7cda9beffab7b0e3b36a060ae62ec9898a212c7a4830ea9933"),
    "Katana early": ("3611", 16, "144bb176212ea5ef5ca7bede30d72a3625a0c943c054f3b0722fbbc35e46e2eb"),
    "Katana context": ("1612", 14, "874d73e79c6c8859094fce1af3a7c85c2d234d40344b2039fb8ce78aa2e6f403"),
    "Visual Concepts": ("1612", 16, "c3054e562dfbd8a94700cde06e1b8cb2039c7f7cdbd6a63b815794883e0780cb"),
    "WinCE worker": ("01e5", 14, "4b1c7ff7d35e6da664f261cdee2b24de41865e8f64eca1403b8d134af083ebb7"),
    "WinCE early": ("01e5", 14, "da163f9eaffac29ee54dae8375fd9e71afc7167cb700fb3ed5a8f24e11867964"),
}

def offsets(data, pattern):
    for m in re.finditer(re.escape(pattern),data):
        if m.start()%2==0:
            yield m.start()

def word(data,i):
    return struct.unpack_from("<H",data,i)[0]

def references(data):
    # Only consider actual MOV.L @(disp,PC),Rn references to aligned
    # literals. Tables containing a register address are common in Katana.
    for value in (0xa05f6c18,0x005f6c18,0xa05f6c00,0x005f6c00):
        for p in offsets(data,struct.pack("<I",value)):
            if p%4: continue
            for i in range(max(0,p-1024),p,2):
                op=word(data,i)
                if op>>12==13 and ((i+4)&~3)+4*(op&255)==p:
                    yield i,(op>>8)&15,value&255

def access(data,pc,reg,base):
    # A driver can retain the register through several short loops (wait
    # for idle, prepare list, start DMA, wait for completion). This bounded
    # linear approximation stops at calls, returns and possible clobbers.
    for j in range(pc+2,min(pc+258,len(data)-1),2):
        op=word(data,j)
        n,m=(op>>8)&15,(op>>4)&15
        if op&0xff00==0x7000+256*reg:
            base+=((op&255)^128)-128
            continue
        if base==24 and op&0xf00f==0x6002 and m==reg: yield j,"read"
        if base==24 and op&0xf00f==0x2002 and n==reg: yield j,"write"
        if base+4*(op&15)==24:
            if op>>12==5 and m==reg: yield j,"read"
            if op>>12==1 and n==reg: yield j,"write"
        if op&0xf0ff in (0x4011,0x4015): continue
        if op==9 or op>>8 in (0x89,0x8b,0x8d,0x8f,0x88,0xc8): continue
        if op>>12==1 or (op>>12==2 and (op&15 in (0,1,2,8,12,13,14,15) or n!=reg)): continue
        if op>>12==6 and op&15 in (4,5,6) and m==reg: break
        if op>>12==3 and (n!=reg or op&15 in (0,2,3,6,7)): continue
        if op>>12==4 and n!=reg and op&0xff in (0,1,8,9,0x10,0x18,0x19,0x20,0x21,0x28,0x29): continue
        if op>>12 in (5,6,7,9,13,14) and n!=reg: continue
        break

def loop(data,site):
    # Look for a short backward branch spanning the MDST read. Record
    # possible timeout and SR changes separately, never infer execution.
    for j in range(site+2,min(site+24,len(data)-1),2):
        op=word(data,j)
        if op in (0xb,0x2b) or op&0xf0ff in (0x400b,0x402b): break
        if op>>8 in (0x89,0x8b,0x8d,0x8f):
            disp=((op&255)^128)-128
        elif op>>12==10:
            disp=((op&4095)^2048)-2048
        else: continue
        target=j+4+2*disp
        if max(0,site-12)<=target<=site:
            prev=[word(data,k) for k in range(max(0,target-40),target,2)]
            body=[word(data,k) for k in range(target,j,2)]
            return dict(read=hex(site),branch=hex(j),target=hex(target),
                        nearby_sr_load=any(x&0xf0ff in (0x400e,0x4007) for x in prev),
                        counter_candidate=any(x&0xf0ff==0x4010 or x&0xf000==0x7000 for x in body))
        if op>>12==10: break

def screen(data):
    drivers=[]
    for name,(suffix,length,digest) in SIGNATURES.items():
        for offset in offsets(data,bytes.fromhex(suffix)):
            end=offset+2
            if end>=length and hashlib.sha256(data[end-length:end]).hexdigest()==digest:
                drivers.append(dict(family=name,after=hex(end)))
    reads,writes,loops=set(),set(),[]
    for pc,reg,base in references(data):
        for j,kind in access(data,pc,reg,base):
            (reads if kind=="read" else writes).add(j)
    for site in sorted(reads):
        hit=loop(data,site)
        if hit: loops.append(hit)
    flags=[]
    if loops: flags.append("busy-loop candidate")
    if any(0<int(hit["read"],16)-w<=8 for w in writes for hit in loops):
        flags.append("possible synchronous submit")
    if any(x["nearby_sr_load"] for x in loops): flags.append("review SR")
    if any(x["counter_candidate"] for x in loops): flags.append("review timeout")
    if len(drivers)+len(writes)>1: flags.append("multiple possible submission sites")
    if not drivers and not writes: flags.append("unresolved submit")
    return dict(drivers=drivers,reads=list(map(hex,sorted(reads))),
                writes=list(map(hex,sorted(writes))),loops=loops,flags=flags)
