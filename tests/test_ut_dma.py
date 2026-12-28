"""Exercise the UT resident with host stand-ins for MMIO and stock driver calls."""
from pathlib import Path
import subprocess
import tempfile

s = Path("game/runtime/ut_lan.h").read_text()
s = s[:s.index("static void install_lan")]
s = s[:s.index("static int lan_open")] + s[s.index("static int lan_close"):]
for old, new in [
    ("((volatile U*)((U)lan_dma|0xa0000000))", "lan_dma"),
    ("((int(*)(U))0x8c1c66fc)", "kick"),
    ("(void*)0x8c1c5a02", "irq"),
    ("(void*)0x8c1c6804", "stock_rx"),
    ("((void(*)(U,B*))0x8c1c6948)", "stock_tx"),
    ("((U(*)(void))0x8c01ec48)", "stock_next"),
]:
    assert s.count(old) == 1
    s = s.replace(old, new)

source = r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned U;
typedef unsigned char B;
static U report[12],ctx[1200],list[512],mode,busy,border,clockval,node[8],device[32],calls,acks,handed;
static B dst[1514];
static int lan_buffer(B*);
static U *reg(U a){
    static U context;
    context=(U)ctx;
    switch(a){
    case 0xffd8000c:return &clockval;
    case 0x8c2f6b74:return &context;
    case 0xa05f6ce8:return &mode;
    case 0xa05f6c18:return &busy;
    case 0xa05f8040:return &border;
    default:return (U*)a;
    }
}
#define REG(a) (*reg(a))
static U irq(U level){return 0;}
static int kick(U dev){return 9;}
static void stock_rx(U dev,U n,B *p){
    assert(dev==(U)device && n<=1514);
    if(!p)lan_buffer(dst);else{assert(p==dst);handed++;}
}
static void stock_tx(U dev,B *p){assert(dev==(U)device && p);acks++;}
static U stock_next(void){calls++;return 37;}
""" + s + r"""
static void response(U key,U n,U cmd){
    lan_dma[0]=convert(((2+((n+3)/4))<<24)|0xe0c081,!mode);
    lan_dma[1]=convert(key,!mode);
    lan_dma[2]=convert((cmd<<24)|(n<<8)|4,!mode);
    for(U i=0;i<128;i++)lan_dma[i+3]=convert(i?0xa5a5a5a5:0x01fea5a5,!mode);
}
int main(void){
    ctx[0xfcc/4]=(U)list;ctx[0xfd8/4]=3;
    ctx[0x10a8/4]=(U)list;ctx[0x10ac/4]=(U)(list+512);
    B send[100]={0};
    for(mode=0;mode<2;mode++){
        session=1;seq=65535;iface=(U)device;closing=0;op=0;
        calls=acks=handed=0;
        clockval=20000;busy_at=0;
        assert(lan_send(send,sizeof send)==0);
        clockval-=500;device[15]=(U)node;device[17]=1;node[6]=80;
        assert(lan_kick(iface)==9 && busy_at==19500);
        assert(lan_send(send,sizeof send)==-6);
        clockval-=500;lan_final();
        assert(stats[0]==1000 && stats[3]==0x01005001);
        assert(convert(list[8+26],!mode)==1000 && convert(list[8+29],!mode)==0x01005001);
        clockval-=1500;lan_final();assert(stats[0]==1000);
        device[15]=device[17]=0;
        assert(op==2 && amount==102);
        response(0x1ffff,512,2);busy=1;
        assert(lan_complete()==37 && handed==0 && op==2);busy=0;
        response(0x1fffe,512,2);lan_complete();
        response(0x1ffff,513,2);lan_complete();
        response(0x1ffff,512,1);lan_complete();
        assert(!handed && !acks && seq==65535 && calls==4);
        response(0x1ffff,512,2);assert(lan_complete()==37);
        assert(!op && !seq && handed==1 && acks==1 && dst[509]==0xa5);
        lan_complete();
        assert(lan_send(send,sizeof send)==0 && busy_ticks==2000);
        lan_final();assert(stats[1]==2000);
        assert(seq==0 && op==2 && handed==1 && acks==1);
        // Omit the completion entirely. The builder must consume it once.
        response(0x10000,512,2);lan_final();
        assert(seq==1 && op==2 && handed==2 && acks==2);
        response(0x10001,512,2);lan_complete();
        memset(send,0x31,sizeof send);
        assert(!lan_send(send,sizeof send));lan_final();
        U frozen[40];memcpy(frozen,list,sizeof frozen);
        lan_close(iface);memset(send,0x55,sizeof send);lan_final();
        assert(!memcmp(frozen,list,sizeof frozen));
        response(0x10002,512,2);lan_complete();
        assert(handed==3 && seq==3);lan_final();assert(op==3);
        response(0x10003,0,3);lan_complete();assert(!iface && !op);
    }
    puts("UT DMA busy, invalid replies, wrap, completion, fallback, close and both byte orders passed");
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = d + "/dma"
    subprocess.run(["gcc", "-O2", "-no-pie", "-Wno-pointer-to-int-cast",
                    "-Wno-int-to-pointer-cast", "-x", "c", "-", "-o", exe],
                   input=source, text=True, check=True)
    subprocess.run([exe], check=True)
