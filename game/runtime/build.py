"""Shared signature checks used by the game scanner and package builders."""
import hashlib,struct,zlib
base=0x8c010000
crc=zlib.crc32
def need(ok,why):
    if not ok:raise ValueError(why)
def one(items,label):
    hits=list(items)
    need(len(hits)==1,f"{label}: expected one match, got {hits}")
    return hits[0]
def word(b,i):return struct.unpack_from('<I',b,i)[0]
def allof(b,seq):
    i=b.find(seq)
    while i>=0:
        yield i
        i=b.find(seq,i+1)
def ptr(b,a):return list(allof(b,struct.pack('<I',a)))
def stack(b):return one(allof(b,bytes.fromhex('00c0008c5345474100f4008c')),'stack fill')
def jump(b):
    return one((i for i in ptr(b,0x8c008300) if any(
        b[j+1] in (0xd1,0xd2) and (j+4&~3)+4*b[j]==i and
        word(b,j+2) in (0x0009412b,0x0009422b)
        for j in range(i-1024,i,2))),'low dispatch')
def modem_workspace(b, address=base):
    """Borrow only physical modem data, never the active mdmAPI PPP queues."""
    signature = bytes.fromhex("55d00000f0d200008ad50000")
    block = one((i for i in allof(b, signature) if i%4==0 and
                 hashlib.sha256(b[i:i+2176]).hexdigest()==
                 "bb5e290d46a00b5555e1b64194fe42df1ee7a85a39d151914181dd57a75dccda"),
                "physical modem data")
    # All supported versions share this prefix. Later tables diverge.
    need(block%4==0 and block>=256, "Invalid modem data offset")
    return address + block + 0x100


def eol_site(b,base,m):
    refs = ptr(b,base+m)
    for shift in (0,20):
        if (refs == [m-6856-shift,m-6248-shift,m-5996-shift] and
                crc(b[m-6092-shift:m-6074-shift])==0x04692be6):
            return refs[-1]
    raise ValueError("EOL layout")


def context_ok(b,base,m):
    ctx = word(b,m+80)
    if base+len(b)<=ctx<=base+0xfefffc:
        return True
    # Two mastered binaries extend through the zeroed Maple BSS.
    return (ctx,crc(b)) in ((0x8c40a638,0x93b6ec60),(0x8c3057d0,0x82f608af)) and word(b,ctx-base)==0


def detect(b,base=base, extended=False):
    # Recognize Katana SDK layouts by function body and pointer relationships.
    def hits():
        for layout,offset,close,event,timer in [
                (0x6f4fcb4e,114,330,384,542),  # ChuChu: timer literal after event
                (0x6f4fcb4e,114,330,450,418),(0x04f2fc31,142,384,538,510)]:
            for i in allof(b,b'\xe6\x2f'):
                if i%2 or crc(b[i:i+48])!=layout:continue
                if b[i+offset:i+offset+12]!=struct.pack('<III',*(base+i+j for j in (0,close,event))):continue
                if crc(b[i+event:i+event+32])!=0x482a7dfd:continue
                yield i+offset,i+timer
    table,timer=one(hits(),'DTE')
    m=one((i for i in allof(b,bytes.fromhex('13d31d90')) if crc(b[i:i+68])==0x58e739a6),'Maple')
    if extended:
        eol_site(b,base,m)
    else:
        need(ptr(b,base+m)==[m-6856,m-6248,m-5996] and crc(b[m-6092:m-6074])==0x04692be6,'EOL layout')
    need(base<=word(b,timer)<base+len(b) and (context_ok(b,base,m) if extended else base+len(b)<=word(b,m+80)<0x8d000000),'timer/context')
    if extended and crc(b)==0x940fd0a6:
        country=0x31db3c
    else:
        country=one((i for i in ptr(b,0xa0600000) if any(b[i-j:i-j+12]==bytes([(j-1)//4])+bytes.fromhex('d30fe2306429240b004360') for j in (100,114,204))),'ID')
    probes=[i+4 for i in ptr(b,0xa0600004) if word(b,i+8)==0xa0600000]
    need(len(probes)<=1,'probe')
    # A CD read followed by execution from the same low address.
    reads=[i+4 for i in ptr(b,0x8c008300) if b[i-0x4c:i-0x46]==bytes.fromhex('12d20b420900')]
    # In the alternate launcher the CD read pointer precedes LOW.
    reads.extend(i-16 for i in ptr(b,0x8c008300)
                 if b[i-106:i-96]==bytes.fromhex("16d3f265f1560b43e364")
                 and b[i-42:i-34]==bytes.fromhex("0bd409d5c7af01e6"))
    need(len(reads)<=1,'CD reader')
    return [crc(b[:256]),len(b),crc(b),stack(b),table,m,timer,country,*[v[0] if v else 0 for v in (probes,)],jump(b),reads[0] if reads else 0]

def dreamkey(dk):
    epilogue=one((i for i in allof(dk,bytes.fromhex("487f264ff668f669f66af66bf66cf66d0b00f66e"))
                  if crc(dk[i-32:i+20])==0xcb85b3ae),"DreamKey CONNECT")
    def candidates():
        for i in ptr(dk,0x4096):
            if i<8 or i+16>len(dk):continue
            tx,tx2,_,rx,rx2,cap=struct.unpack_from("<6I",dk,i-8)
            if tx==tx2 and rx==rx2 and cap==0x4096 and base+len(dk)<=tx and rx==tx+cap:
                yield i-8
    rings=one(candidates(),"DreamKey rings")
    status=word(dk,one(ptr(dk,base+rings),"DreamKey TX")+0x28)
    need(status==word(dk,rings+12)+0x4096+4 and status<0x8d000000 and epilogue%4==0,"DreamKey status")
    return epilogue,rings,status
