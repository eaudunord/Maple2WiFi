# Executed by flycast_test.py in an isolated PAL Flycast directory.
import hashlib
from build_pal import PAL_ID, verify_disc
ip,boot=verify_disc(Path(sys.argv[1]))
pkg=Path(sys.argv[2]).read_bytes()
assert pkg[:4]==b"MRL1" and pkg[16:48]==PAL_ID
assert struct.unpack_from("<III",pkg,4)==(len(boot),len(pkg),0)
assert hashlib.sha256(pkg[128:]).digest()==pkg[48:80]
assert pkg[128:]==Path("boot.mrl").read_bytes() and len(pkg)<=16512
base=0x8c010000
def put(a,b):
    for i in range(0,len(b),128):
        g.write(a+i,b[i:i+128])
    assert g.read(a,len(b))==b
def sample():
    print("low nonzero",sum(bool(x) for x in g.read(0x8c004000,16384)),
          "IP payload intact",g.read(0x8c008150,106)==ip[0x150:0x1ba],flush=True)

for t in [1]+[0.35]*60:
    go(t)
    if word(base+44)==0x8c013380 and 0x8c008000<=g.pc()<=base:
        break
else:
    raise RuntimeError("missed IP boot")
assert g.read(base,len(boot))==boot
# Exactly the two changes made by package_apply. No gameplay writes.
put(0x8c004000,pkg[128:].ljust(16384,b"\0"))
put(base+44,struct.pack("<I",0x8c004000))
for a in [0x8c012f0c,0x8c008428,0x8c03575c]:
    g.bp(a)
    r=go(20)
    g.bp(a,False)
    assert r[16]==a
    if a==0x8c012f0c:
        assert word(0x8c008308)==0x8cb00000
    elif a==0x8c008428:
        assert word(0x8c008308)==a and word(0x8c0357bc)==0x8c3ceb34
        ref={a:g.read(a,b-a) for a,b in [(0x8c3cec66,0x8c3cecec),(0x8c3ceebc,0x8c3ceecc),(0x8c3cfc00,0x8c3cfc48),(0x8c3d04c0,0x8c3d04fa)]}
        provider=g.read(0x8c3c8bb8,12)
ret=0x8c03575c
code=Path("commands.bin").read_bytes()
driver=Path("repeat.bin").read_bytes()
sy={name:int(addr,16) for addr,k,name in (line.split() for line in subprocess.check_output(["sh-elf-nm","repeat.elf"],text=True).splitlines())}
aux=Path("aux.bin").read_bytes()
state=sy["_link_state"]
initial=g.read(state,1588)
assert not any(initial[:64]+initial[72:])
assert struct.unpack_from("<II",initial,64)==(0xff00,121)
queue=Path("queue.bin").read_bytes()
assert g.read(0x8c3cf5a0,len(queue))==queue
rings=0x8c4fb0e4
owner=0x8c32c50c
override=0x8c504760
assert word(owner)==0 and not any(g.read(override,16))
g.bp(0x8c1fdd66)  # Unexpected physical open during the BBA test is a failure.
for a,name in [(0x8c0357bc,"present"),(0x8c0365a4,"present"),
               (0x8c03658c,"link_ready"),(0x8c370344,"maple_final")]:
    assert word(a)==sy["_"+name],(hex(a),hex(word(a)))
for i,name in [(0,'open_link'),(4,'send_frame'),(5,'stop'),(6,'mac')]:
    assert word(0x8c3c8bb4+4*i)==sy["_"+name]
assert g.read(0x8c3c8bb8,12)==provider
print("PASS selector installed virtual BBA",flush=True)
print("OBS selection",hex(r[16]),word(0x8c338b90),word(0x8c461c00),flush=True)
assert r[16]==ret and word(0x8c338b90)==2 and word(0x8c461c00)==1
ctx=word(0x8c562834)
if 0x8c010000<=ctx<0x8d000000:print('OBS ctx',hex(ctx),*[hex(word(ctx+a)) for a in (0xfcc,0xfd8,0x10a8,0x10ac,0x10b8)],hex(word(0xa05f6ce8)),flush=True)


frame=bytes.fromhex("ffffffffffff0200000000010806")+bytes(i%251 for i in range(1500))
def until(a):
    g.bp(a)
    v=go(0.65)
    g.bp(a,False)
    assert v[16]==a
    return v
def command(cmd):
    original=g.cmd("g")
    state=bytearray.fromhex(original)
    # The title reuses high RAM during startup. Stage the test fixture only
    # while stopped and restore all borrowed bytes before resuming the game.
    areas=[(0x8ce00000,code),(0x8ce00900,struct.pack("<II",cmd,len(frame)))]
    if cmd==2:areas.append((0x8ce01000,frame))
    saved=[(addr,g.read(addr,len(data))) for addr,data in areas]
    saved.append((0x8ce07e00,g.read(0x8ce07e00,512)))
    for addr,data in areas:put(addr,data)
    struct.pack_into("<III",state,60,0x8ce08000,sy["_test"],0x8c010100)
    struct.pack_into("<I",state,88,struct.unpack_from("<I",state,88)[0]|0xf0)
    assert g.cmd("G"+state.hex())=="OK"
    v=until(0x8c010100)
    for addr,data in saved:put(addr,data)
    assert g.cmd("G"+original)=="OK"
    print("command",cmd,hex(v[0]),flush=True)
    return v[0]
def swap(b):
    return b"".join(b[i:i+4][::-1] for i in range(0,len(b),4))
def poll(q=None,init=False,wire=False,early=True):
    if q and early:
        # Use the real interrupt entry, after the stock Maple lock drops.
        v=until(sy["_maple_complete"])
        assert v[17]==0x8c36f116 and not word(0xa05f6c18)&1 and word(state)
        valid=(q[4:8]==struct.pack(">HH",word(state+4),word(state+8))
               and q[8]==word(state+12) and q[11]==4)
        put(0xac3d00c0,swap(q if wire else q[:1]+bytes.fromhex("e0c081")+q[4:]))
        until(0x8c36f116)
        assert word(state)==int(not valid)
        q=None
    v=until(0x8c3702e6)
    assert v[3]==sy["_maple_final"] and not word(0xa05f6c18)&1
    if init:
        assert command(1)==0 and command(4)==0
        before=g.read(rings,6400)
        for guard in (owner,override,override+4,override+8,override+12):
            put(guard,struct.pack("<I",1))
            assert command(2)==0xffffffff  # Native wrapper maps all negative results to -1.
            put(guard,bytes(4))
        assert g.read(rings,6400)==before
        assert command(2)==0
    print('state',g.read(state,44).hex(),hex(word(ctx+0x10b8)),hex(word(0xa05f6ce8)),flush=True)
    if q:
        put(0xac3d00c0,swap(q if wire else q[:1]+bytes.fromhex("e0c081")+q[4:]))
    until(0x8c3702ea)
    last=word(ctx+0xfcc)
    end=last+word(ctx+0xfd8)*4
    print("list",hex(last),hex(end),hex(word(last)),hex(word(end)),flush=True)
    if word(last)&0x80000000:
        return None
    header=word(end)
    assert header&0xffffff00==0x80030000 and word(end+4)==0xc3d00c0
    data=swap(g.read(end+8,4*((header&255)+1)))
    print("request",data[:12].hex(),flush=True)
    assert data[0]==header&255 and data[1:4]==bytes.fromhex("c0e080") and data[11]==4
    return data
op=poll(init=True)
assert op[4:9]==bytes.fromhex('0001000001')
assert poll(op[:-1]+b"\x05")==op
assert word(state+36)==1
q=poll(op,early=False)  # Late OPEN must still work at the list builder.
assert q[8]==2 and command(4)==1
assert poll(op)==q
stream=b""
for size in (512,512,492):
    if stream:q=poll(q)
    assert int.from_bytes(q[9:11],"big")==size
    stream+=q[12:]
assert stream==len(frame).to_bytes(2,"big")+frame
q=poll(q)
slot=0x8c5b85dc
assert struct.unpack("<3I",g.read(slot,12))==(1,7,1514)
assert g.read(slot+12,1514)==frame
assert command(3)==0 and command(4)==0
q=poll(q)
assert q[8]==3 and poll(q) is None
assert command(1)==0
op=poll()
assert op[4:9]==bytes.fromhex("0002000001")
assert poll(q)==op
def dhcp(message):
    # Construct client traffic only. All replies come from firmware.
    mac=bytes.fromhex("024d32570002")
    packet=bytearray(300)
    packet[:8]=bytes.fromhex("0101060012345678")
    packet[28:34]=mac
    packet[236:243]=bytes.fromhex("638253633501")+bytes([message])
    options=bytes.fromhex("3204c0a800623604c0a80001") if message==3 else b""
    packet[243:244+len(options)]=options+b"\xff"
    h=bytearray.fromhex("45000148000000004011000000000000ffffffff")
    total=sum(struct.unpack(">10H",h))
    while total>>16:
        total=(total&65535)+(total>>16)
    struct.pack_into(">H",h,10,65535-total)
    return b"\xff"*6+mac+b"\x08\x00"+h+struct.pack(">4H",68,67,308,0)+packet

if len(sys.argv)>3:
    with subprocess.Popen(sys.argv[3:],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True) as peer:
        def exchange(req):
            print(req.hex(),file=peer.stdin,flush=True)
            while True:
                line=peer.stdout.readline()
                assert line,"firmware peer exited"
                if line.startswith("MAPLE "):
                    return poll(bytes.fromhex(line[6:]),wire=True)
        assert exchange(op)==op  # Ethernet initialization defers the first reply
        q=exchange(op)
        assert q[8]==2 and command(4)==1
        for msg,index,expected in [(1,1,2),(3,2,5)]:  # Discover/OFFER, Request/ACK
            frame=dhcp(msg)
            assert command(2)==0
            q=exchange(q)
            assert q[12:14]==struct.pack(">H",len(frame)) and q[14:14+len(frame)]==frame
            q=exchange(q)
            q=exchange(q)
            addr=slot+index*0x60c
            print("DHCP ring",struct.unpack("<3I",g.read(addr,12)),flush=True)
            assert struct.unpack("<3I",g.read(addr,12))==(1,7,342)
            rx=g.read(addr+12,342)
            assert rx[12:14]==b"\x08\x00" and rx[34:38]==struct.pack(">HH",67,68)
            assert rx[46:50]==frame[46:50] and rx[58:62]==bytes([192,168,0,98])
            assert rx[282:285]==bytes([53,1,expected]),rx[282:285].hex()
            assert rx[299:303]==bytes([255,255,255,0])
            assert rx[305:309]==bytes([192,168,0,1])
            assert rx[311:315]==bytes([192,0,2,53])
        print("PASS firmware DHCP OFFER and ACK through native IPv4 callbacks",flush=True)
else:
    assert poll(op)[8]==2 and command(4)==1
# The PAL login sequence sends an ACK then 204 bytes of application
# data. Exercise the native dispatcher before another Maple poll.
def enqueue(size,fill,expected=0):
    global frame
    frame=bytes([fill])*size
    assert command(2)==expected
    return struct.pack(">H",size)+frame
# Retire the last empty request with an empty reply.
def ack(req):
    return bytes([2])+req[1:9]+bytes([0,0,4])
if len(sys.argv)==3:
    q=poll()
burst=enqueue(54,1)+enqueue(258,2)+enqueue(54,3)+enqueue(258,4)
enqueue(54,5,0xffffffff)
q=poll(ack(q))
assert q[12:]==burst[:512] and poll()==q
q=poll(ack(q))
assert q[12:]==burst[512:]
q=poll(ack(q))
assert len(q)==12
# Append during a pending DATA request. Its retry must be byte-identical.
first=enqueue(54,6)
q=poll(ack(q))
assert q[12:]==first
second=enqueue(258,7)
assert poll()==q
q=poll(ack(q))
assert q[12:]==second
q=poll(ack(q))
assert len(q)==12
print("PASS ACK + data, four-frame burst, backpressure and immutable retries",flush=True)
# Fill every slot, including the last byte of the fourth payload.
# A 512-byte request can consume the last 492 bytes of frame one and
# the first 20 of frame two. Only frame one's storage then becomes free.
guards=[rings+i*1600+1516 for i in range(4)]
for addr in guards:put(addr,bytes([0xa5])*84)
before=g.read(rings-4,4),g.read(rings+6400,16)
stream=b"".join(enqueue(1514,i) for i in range(1,5))
enqueue(1514,5,0xffffffff)
for index in range(3):
    q=poll(ack(q))
    assert q[12:]==stream[:512]
    stream=stream[512:]
    enqueue(1514,5,0xffffffff)
assert poll()==q
q=poll(ack(q))
stream+=enqueue(1514,5)
enqueue(54,6,0xffffffff)
assert poll()==q
while stream:
    n=min(len(stream),512)
    assert int.from_bytes(q[9:11],"big")==n and q[12:12+n]==stream[:n]
    stream=stream[n:]
    q=poll(ack(q))
assert len(q)==12
assert all(g.read(a,84)==bytes([0xa5])*84 for a in guards)
assert (g.read(rings-4,4),g.read(rings+6400,16))==before
assert word(owner)==0 and not any(g.read(override,16))
assert g.read(0x8c3cf5a0,len(queue))==queue
print("PASS four 1514-byte frames, per-frame reuse, wrap, guards and ownership",flush=True)
# Fast-forward to the last two polls of the timeout.
put(state+36,struct.pack("<I",178))
assert poll()[8]==2
assert poll() is None and command(4)==0
# A modem takeover must cancel a pending transmission before its retry.
assert command(3)==0 and command(1)==0
op=poll()
q=poll(ack(op))
enqueue(1514,7)
q=poll(ack(q))
assert len(q)==524
put(owner,struct.pack("<I",1))
assert poll() is None and command(4)==0
put(owner,bytes(4))
g.bp(0x8c1fdd66,False)
print("PASS pending retry cancelled on modem ownership change",flush=True)
sample()
assert not any(g.read(0x8c004000,16384))
assert g.read(0x8c008150,106)==ip[0x150:0x1ba]
for a,b in [(0x8c3cec66,0x8c3cecec),(0x8c3ceebc,0x8c3ceecc),(0x8c3cfc00,0x8c3cfc48),(0x8c3d04c0,0x8c3d04fa)]:
    assert g.read(a,b-a)==ref[a]
assert g.read(0x8c3cecec,len(aux))==aux and g.read(0x8c3cfc48,len(driver))==driver
print("PASS repeated Maple DMA, retries, busy, echo, close and reopen")
