"""Sega Rally 2 JP. Map the shipped WinCE driver and prepare an emulator-only call probe."""
from pathlib import Path
import re,struct,sys,json
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools"))
from compat_scan import Disc,sha,need

def u16(b,i):return struct.unpack_from("<H",b,i)[0]
def u32(b,i):return struct.unpack_from("<I",b,i)[0]
def string(b,i):return b[i:b.index(b"\0",i)].decode("ascii")

class PE:
    def __init__(self,b):
        p=u32(b,60)
        need(b[p:p+4]==b"PE\0\0","PE header")
        a=p+24
        self.base=u32(b,a+28)
        self.sections=[struct.unpack_from("<8sIIII",b,a+u16(b,p+20)+40*i)
                       for i in range(u16(b,p+6))]
        self.b=b
        self.export=u32(b,a+96)
        self.imports=u32(b,a+104)

    def offset(self,rva):
        for _,_,va,n,o in self.sections:
            if va<=rva<va+n:return o+rva-va
        raise ValueError("unmapped RVA")

    def names(self):
        b=self.b
        e=self.offset(self.export)
        names=self.offset(u32(b,e+32))
        ordinals=self.offset(u32(b,e+36))
        return {u32(b,e+16)+u16(b,ordinals+2*i):string(b,self.offset(u32(b,names+4*i)))
                for i in range(u32(b,e+24))}

    def calls(self,names):
        b=self.b
        t=self.offset(self.imports)
        while u32(b,t+12):
            if string(b,self.offset(u32(b,t+12))).lower()=="coredll.dll":break
            t+=20
        else:raise ValueError("COREDLL import")
        slot=u32(b,t+16)
        look=self.offset(u32(b,t) or slot)
        calls={}
        while u32(b,look):
            entry=u32(b,look)
            need(entry>>31,"expected ordinal import")
            name=names[entry&65535]
            if re.fullmatch("ReadFile|WriteFile|CreateFileW|CloseHandle|GetOverlappedResult|.*Comm.*",name):
                pattern=bytes.fromhex("01d002602b400900")+struct.pack("<I",self.base+slot)
                need(b.count(pattern)==1,"ambiguous thunk")
                off=b.index(pattern)
                rva=next(va+off-o for _,_,va,n,o in self.sections if o<=off and off+12<=o+n)
                calls[name]=dict(ordinal=entry&65535,iat=slot,thunk=rva,offset=off,
                                 expected=pattern.hex())
            look+=4;slot+=4
        return calls

def rom(b):
    # This build's first sector is outside the CE address space.
    def off(addr):
        pos=addr-0x8c010000+2048
        need(2048<=pos<len(b),"ROM address")
        return pos
    hdr=off(u32(b,0x2408))
    count=u32(b,hdr+16)
    need(count==25 and u32(b,hdr+8)==0x8c010000,"ROM layout")
    drivers={}
    for i in range(count):
        record=hdr+84+i*32
        name=string(b,off(u32(b,record+16)))
        if name not in ("sh4ser.dll","maple.dll","wdmlib.dll"):continue
        e=off(u32(b,record+20))
        o=off(u32(b,record+24))
        size,rva,_,addr=struct.unpack_from("<4I",b,o)
        start=off(addr)
        drivers[name]=dict(file_offset=start,physical_alias=addr,
            preferred=u32(b,e+8)+rva,size=size,sha256=sha(b[start:start+size]))
    need(len(drivers)==3,"embedded drivers")
    f=hdr+84+count*32
    need(string(b,off(u32(b,f+20)))=="default.fdf","registry file")
    return dict(drivers=drivers,registry=off(u32(b,f+24)),compressed_size=u32(b,f+16))

def plan(disc):
    exe=disc.get("RALLY2.EXE")
    need(sha(exe)=="96d22dd189e15bece7d6097f70ee94020280f657178589264d537812b6816c8d","stock Rally executable")
    number="0352002700"
    need(exe[0xa6a98:0xa6aac]==number.encode("utf-16le"),"dial number")
    os=disc.get("0WINCEOS.BIN")
    dll=disc.get("DWANGO.DLL")
    core=disc.get("COREDLL.DLL")
    need(sha(os)=="26fd1b380981588989473e3c6ad32d6778b7f39c292d6376bf022790867fd67a","WinCE revision")
    need(sha(dll)=="665cd8349c7a37f2896d8263fcb75ef19d67ae477fa37e9d36932d2324813cad","DWANGO revision")
    need(sha(core)=="3b8ca1211a58f95b48b5dbbac0f74567d99dddaa8e9f615d8c06869445166cf1","COREDLL revision")
    image=PE(dll)
    calls=image.calls(PE(core).names())
    exports=PE(core)
    header=exports.offset(exports.export)
    table=exports.offset(u32(core,header+28))
    for call in calls.values():
        index=call["ordinal"]-u32(core,header+16)
        need(0<=index<u32(core,header+20),"COREDLL export index")
        call["target_rva"]=u32(core,table+4*index)
        exports.offset(call["target_rva"])
    need(len(calls)==14 and image.offset(u32(dll,0x8a54)-image.base)==calls["CreateFileW"]["offset"],"device open")
    path=image.offset(u32(dll,0x8a28)-image.base)
    need(dll[path:path+26]=="\\Device\\COM6\0".encode("utf-16le"),"device path")
    need(sha(dll[:path+22]+b"1"+dll[path+23:])==
         "ad73a4a6bab4bff54fb081e137ffada9c19b7a0a518b1a64e20eeb41a683db3d","SCIF reference")
    return dict(executable=sha(exe),dial=number,os=rom(os),device_offset=path,device_rva=u32(dll,0x8a28)-image.base,
                imports=calls,stock=sha(dll))

def driver_objects(ram,manifest):
    # Nine dispatch entries relative to each ROM text section. The other
    # two slots were null on stock CE. Never assume a fixed heap location.
    offsets={
        "sh4ser.dll":(0x120,0xc8,0x13c,0x174,0x1ac,0x1c8,None,0x190,0x190,None,0x158),
        "maple.dll":(0x4f0,0x454,0x4c0,0x4d8,0x4f8,0x4f8,None,0x4a8,0x4a8,None,0xcd8),
    }
    found={}
    for name,layout in offsets.items():
        d=manifest["os"]["drivers"][name]
        start=d["physical_alias"]-0x8c000000
        need(start>=0 and sha(ram[start:start+d["size"]])==d["sha256"],name+" code mismatch")
        pattern=struct.pack("<11I",*(d["preferred"]+v if v else 0 for v in layout))
        found[name]=[0x8c000000+m.start()-20 for m in re.finditer(re.escape(pattern),ram)
                     if m.start()>=20 and m.start()%4==0]
    return found

def inspect_ram(ram,manifest):
    """Find physical evidence independently, even when CE pages are scattered.

    A raw DLL copy can match the first pattern. Require agreement across
    all resolved imports before reporting a candidate COREDLL base.
    """
    need(len(ram)==0x1000000,"expected 16 MiB main RAM")
    calls=list(manifest["imports"].values())
    need(len(calls)==14,"unexpected import count")
    result={"drivers":driver_objects(ram,manifest),
            "thunk_pages":[],"resolved_pages":[],"device_pages":[]}
    for page in range(0,len(ram),4096):
        def base(field,delta,subtract,opcode=b""):
            candidate=None
            for item in calls:
                pos=page+(item[field]&4095)
                if ram[pos:pos+len(opcode)]!=opcode:return None
                value=u32(ram,pos+delta)-item[subtract]
                if value<=0 or value&4095:return None
                if candidate is not None and value!=candidate:return None
                candidate=value
            return candidate
        addr=0x8c000000+page
        dll=base("thunk",8,"iat",bytes.fromhex("01d002602b400900"))
        if dll:result["thunk_pages"].append((addr,dll))
        core=base("iat",0,"target_rva")
        if core:result["resolved_pages"].append((addr,core))
        for port in ("COM6","COM1"):
            if ram.startswith(("\\Device\\"+port+"\0").encode("utf-16le"),page+(manifest["device_rva"]&4095)):
                result["device_pages"].append((addr,port))
    return result

def relay(target,counter):
    # Synthetic test only. The thunk tail-calls a relay which increments a
    # best-effort counter then goes through the original IAT. No stack use.
    # r0 and r1 are volatile. Argument registers, PR and SR are untouched.
    return struct.pack("<8H2I",0xd103,0x6012,0x7001,0x2102,
                       0xd002,0x6002,0x402b,9,counter,target)

def fixture(plan):
    # Isolated pre-boot Flycast memory. Never deploy these addresses in CE.
    start=0x8c800000
    code=bytearray(2048)
    for i,site in enumerate(plan["imports"].values()):
        at=64*i
        stub=start+at+16
        struct.pack_into("<4HI",code,at,0xd001,0x402b,9,9,stub)
        code[at+16:at+40]=relay(start+at+40,start+at+44)
        struct.pack_into("<I",code,at+40,start+0x600+4*i)
        struct.pack_into("<HH",code,0x600+4*i,0x000b,9)
    return code

if __name__=="__main__":
    result=plan(Disc(Path(sys.argv[1])))
    if len(sys.argv)==3:
        print(json.dumps(inspect_ram(Path(sys.argv[2]).read_bytes(),result),indent=2))
        sys.exit(0)
    Path("rally.json").write_text(json.dumps(result,indent=2))
    Path("relay-test.bin").write_bytes(fixture(result))
    print("WinCE ROM and",len(result["imports"]),"DWANGO thunks verified")
