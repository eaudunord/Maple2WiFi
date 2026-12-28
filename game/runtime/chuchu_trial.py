"""Destructive offline test in a disposable Flycast process only.
Call after Trial.install and gameplay startup. Stop the emulator afterwards.
The debugger drives stock open/drop routines and supplies synthetic Maple ACKs.
"""
import struct


def test_lines(t, go, until):
    if not __debug__:
        raise RuntimeError("Assertions required")
    g, s, image = t.g, t.sy, 0x8c010000
    assert t.m["source"] == "a6eb61e09961432cc671c05f1157a7d7acba06f54265fff9cb3190aee519a5b1"
    assert t.verify("1ST_READ.BIN", 1)[14] == 0
    assert "_line_edges" in s
    def word(a):return int.from_bytes(g.read(a,4),'little')
    def put(a,x):g.write(a,struct.pack('<I',x))
    for _ in range(40):
        regs=struct.unpack_from('<23I',bytes.fromhex(g.cmd('g')))
        if not regs[22]&0x300000f0 and image<=regs[16]<0x8d000000:break
        if regs[16]==0x8c00fa00 and image<=regs[17]<0x8d000000:until(regs[17],2);break
        else:go(.2)
    else:raise RuntimeError('No running game thread')
    original=g.cmd('g')
    stop=0x8c010100
    def call(addr,arg=0):

        regs=bytearray.fromhex(original)
        g.write(0x8ce0b000,struct.pack('<4HII',0xd401,0xd202,0x422b,9,arg,addr))
        struct.pack_into('<III',regs,60,0x8ce0a000,0x8ce0b000,stop)
        struct.pack_into('<I',regs,88,0x400000f0)
        assert g.cmd('G'+regs.hex())=='OK'
        until(stop,.45)
        assert g.pc()==stop
        result=int.from_bytes(bytes.fromhex(g.cmd('g'))[:4] ,'little')
        assert g.cmd('G'+original)=='OK'
        return result
    put(0x8ce0e000,0)
    assert call(0x8c06634a,0x8ce0e000)==0
    def v(k):return word(s['_'+k])
    def snap():
        print('DTR',*[v(k) for k in ('line_events','line_bits','line_edges','closing','state','session','op')],flush=True)
    snap()
    assert v('line_bits')==3 and not v('closing')
    ctx=0x8ce10000
    last=0x8ce12000
    put(s['_runtime_context'],ctx-4);put(ctx-4,ctx)
    for off,x in [(0xfcc,last),(0xfd8,3),(0x10a8,last),(0x10ac,last+2048),(0x10b8,0)]:put(ctx+off,x)
    fmt=('<' if word(0xa05f6ce8)&1 else '>')+'III'
    def poll(op):
        put(last+12,0)
        call(s['_final'])
        if not op:
            assert word(last+12)==0
            return
        h,key,ctrl=struct.unpack(fmt,g.read(last+20,12))
        print('packet',hex(h),hex(key),hex(ctrl),flush=True)
        assert ctrl>>24==op and h&0xffffff==0xc0e080
        return key,ctrl
    def ack(key,op,data=b''):
        pad=data+b'\0'*(-len(data)%4)
        if fmt[0]=='<':pad=b''.join(pad[i:i+4][::-1] for i in range(0,len(pad),4))
        g.write(s['_dma'],struct.pack(fmt,((2+len(pad)//4)<<24)|0xe0c081,key,op<<24|len(data)<<16|1)+pad)
    def connect():
        key,_=poll(1)
        ack(key,1)
        key,_=poll(2)
        ack(key,2,b'CONNECT')
        key,_=poll(2)
        call(s['_pump'])
        snap()
        assert word(0x8c28550c)==0xb0
        return key
    key=connect()
    # Vary only the RTS bit through the actual callback and stock getter.
    put(0x8ce0d000,0x20000000)
    for bits in [1,3]:
        g.write(0x8c285508,bytes([bits]))
        call(s['_dte_event'],0x8ce0d000)
        assert v('line_bits')==bits and not v('closing')
    for attempt in range(2):
        call(0x8c066334)
        snap()
        assert v('line_edges')==attempt+1 and v('closing') and not v('line_bits')&1
        call(s['_pump'])
        assert word(0x8c28550c)==0x30
        assert poll(2)[0]==key
        ack(key,2)
        close=poll(3)
        assert close[1]==0x03000001 and poll(3)==close
        if attempt:call(0x8c06634a,0x8ce0e000)
        ack(close[0],3)
        poll(0)
        assert v('state')==0
        if not attempt:
            call(s['_pump']);poll(0)
            call(0x8c06634a,0x8ce0e000)
        call(s['_pump']);snap()
        assert v('session')==attempt+2 and v('state')==1
        key=connect()
    assert t.report()[14]==1
    print('PASS stock disconnect, RTS isolation, retry, DCD and two reopens with one DTE open')
