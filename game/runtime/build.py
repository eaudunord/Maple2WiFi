"""Run in a private build directory with stock BIN files, IP.BIN and a KOS toolchain."""
import hashlib,struct,subprocess as sp,sys,zlib
from pathlib import Path
here=Path(__file__).resolve().parent
base=0x8c010000
crc=zlib.crc32
def need(ok,why):
    if not ok:raise ValueError(why)
def one(items,label):
    hits=list(items)
    need(len(hits)==1,f"{label}: expected one match, got {hits}")
    return hits[0]
def word(b,i):return struct.unpack_from('<I',b,i)[0]
def stock(name,digest):
    b=Path(name).read_bytes()
    need(hashlib.sha256(b).hexdigest()==digest,name)
    return b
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


def detect(b,base=base):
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
    need(ptr(b,base+m)==[m-6856,m-6248,m-5996] and crc(b[m-6092:m-6074])==0x04692be6,'EOL layout')
    need(base<=word(b,timer)<base+len(b) and base+len(b)<=word(b,m+80)<0x8d000000,'timer/context')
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

def main():
    app=stock("1ST_READ.BIN","6efd2be0aba141ab92b1281fd9a885c8ca0482208c725c4087ee68a16b22a3ba")
    rows=[detect(stock(n,d)) for n,d in (
        ("DAYNET.BIN","f604579e393aca1d5bf2da7bbf8a66d4a7f62cd0f667eca396796c633db5a67a"),
        ("2_DP.BIN","f40fa04365488800de203528a1ac04a0b22f2de7dafa5351f5c838f5d0d70755"))]
    for row,name in zip(rows,("DAYNET.BIN","2_DP.BIN")):
        row.append(modem_workspace(Path(name).read_bytes()))
    dk=Path("2_DP.BIN").read_bytes()
    epilogue,rings,status=dreamkey(dk)
    with open("profiles.h","w") as f:
        print("#define DK_RETURN",hex(base+epilogue),file=f)
        print("#define DK_RINGS",hex(base+rings),file=f)
        print("#define DK_TX",hex(word(dk,rings)),file=f)
        print("#define DK_RX",hex(word(dk,rings+12)),file=f)
        print("#define DK_STATUS",hex(status),file=f)
        print("static const struct Profile {U prefix,size,crc,stack,table,maple,timer,country,probe,jump,read,workspace;} profiles[]={",file=f)
        for row in rows:print("{"+",".join(map(hex,row))+"},",file=f)
        print("};",file=f)
    sp.run(["sh-elf-gcc","-ml","-m4-single-only","-Os","-ffreestanding","-fno-builtin","-nostdlib","-I.","-Wl,-T,"+str(here/"runtime.ld"),here/"driver.c","-o","driver.elf"],check=True)
    sp.run(["sh-elf-objcopy","-O","binary","driver.elf","driver.bin"],check=True)
    symbols=sp.check_output(["sh-elf-nm","-n","driver.elf"]).decode()
    Path("symbols").write_text(symbols)
    sy={n:int(a,16) for a,k,n in (s.split() for s in symbols.splitlines() if s.strip())}
    driver=Path('driver.bin').read_bytes()
    ip=Path("IP.BIN").read_bytes()
    need(crc(ip)==0x5a0b36cb and not any(ip[0x4400:0x5800]),"IP layout")
    hand=one(allof(app,bytes.fromhex("262031d002602b4009000900")),"embedded loader")
    edits={stack(app):0x8c00d800,jump(app):sy['_low_jump'],hand:0xd0012026,hand+4:0x0009402b,hand+8:sy['_arrive']}
    for off in (0xc6a4,0x383a0):
        need(word(app,off)==0x8c1bfe2e,'launcher reader')
        edits[off]=sy['_after_read']
    x=bytearray(app)
    for o,v in edits.items():struct.pack_into("<I",x,o,v)
    Path("main.ram").write_bytes(x)
    with open("payload.h","w") as f:
        print("#define GAME_SIZE",len(x),"\n#define STOCK_CRC",hex(crc(app)),"\n#define RESULT_CRC",hex(crc(x)),file=f)
        print("static void install(unsigned char *game){",file=f)
        for o,v in edits.items():print(f"*(uint32_t *)(game+{o})={hex(v)};",file=f)
        print("}\nstatic const unsigned char code[]={",file=f)
        for i in range(0,len(driver),24):print(",".join(map(str,driver[i:i+24]))+",",file=f)
        print("};",file=f)
    print("Resident",len(driver),hex(sy['_report']))
    if len(sys.argv)>1:
        import shutil
        src=here.parent/"resident"
        out=Path("kos-src")
        out.mkdir(exist_ok=True)
        for filename in ("handoff.s","CMakeLists.txt"):
            shutil.copyfile(src/filename,out/filename)
        shutil.copyfile("payload.h",out/"payload.h")
        loader=(src/"loader.c").read_text()
        loader=loader.replace("Alien Front Online US","Daytona USA").replace("MK-51171  V1.000","MK-51037  V1.004").replace("MK-51171 US v1.000","MK-51037 US v1.004").replace("stock AFO","Daytona").replace("Launching AFO","Daytona Runtime 01")
        loader=loader.replace("if(memcmp(image+0x40", "if(checksum(image,IP_SIZE)!=0x5a0b36cb || memcmp(image+0x40")
        # This release has a single verified stock extent. Reading it
        # directly also lets the private emulator fixture boot this same
        # loader without changing the original executable.
        loader=loader.replace("IP_SIZE+GAME_SIZE+31u)&~31u","IP_SIZE+GAME_SIZE+2047u)&~2047u")
        a=loader.index("    file_t fd=")
        b=loader.index('    show("Checking stock',a)
        loader=loader[:a]+"""    for(unsigned i=0;i<(GAME_SIZE+2047)/2048;){
        unsigned n=(GAME_SIZE+2047)/2048-i;
        if(n>32)n=32;
        if(cdrom_read_sectors(game+i*2048,548018+150+i,n)!=ERR_OK)stop("Disc read failed.");
        i+=n;
    }
"""+loader[b:]
        loader=loader.replace("    source=(uintptr_t)image","    memcpy(image+0x4400,code,sizeof code);\n    source=(uintptr_t)image")
        need("memcpy(image+0x4400" in loader and "0x5a0b36cb" in loader,"loader template")
        (out/"loader.c").write_text(loader)
        sp.run(["cmake","-G","Ninja","-S",out,"-B","kosbuild","-DCMAKE_TOOLCHAIN_FILE="+str(Path(sys.argv[1]).resolve())],check=True)
        sp.run(["cmake","--build","kosbuild"],check=True)
if __name__=="__main__":main()
