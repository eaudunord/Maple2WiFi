"""Exercise the UT resident with host stand-ins for MMIO and stock driver calls."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
custom = __name__ == "__main__" and len(sys.argv)>1
s = (Path(sys.argv[1]) if custom else root/"game/runtime/ut_lan.h").read_text()
s = s[:s.index("#ifndef RELOAD_LAN")]
s = s[:s.index("static int lan_open")] + s[s.index("static int lan_close"):]
for old, new in [
    ("((volatile U*)((U)lan_dma|0xa0000000))", "lan_dma"),
    ("((int(*)(U))DC_KICK)", "kick"),
    ("(void*)DC_MASK", "irq"),
    ("(void*)DC_RX", "stock_rx"),
    ("((U(*)(void))DC_UNLOCK)", "stock_next"),
]:
    assert s.count(old) == 1
    s = s.replace(old, new)
assert s.count("((void(*)(U,B*))DC_TX)") == 2
s = s.replace("((void(*)(U,B*))DC_TX)", "stock_tx")

source = r"""
#include <assert.h>
#include <string.h>
#include <stdio.h>
typedef unsigned U;
typedef unsigned char B;
static U report[12],ctx[1200],list[512],mode,busy,clockval,node[8],device[32],calls,acks,handed;
static B dst[1514];
static int lan_buffer(B*);
#ifdef UT_SCENARIOS
static void on_tx(B*);
static void on_rx(B*,U);
#endif
static U *reg(U a){
    static U context;
    context=(U)ctx;
    switch(a){
    case 0xffd8000c:return &clockval;
    case 0x8c2f6b74:return &context;
    case 0xa05f6ce8:return &mode;
    case 0xa05f6c18:return &busy;
    case 0xa05f8040:assert(0 && "Normal builds must leave the video border alone");
    default:return (U*)a;
    }
}
#define REG(a) (*reg(a))
static U irq(U level){return 0;}
static int kick(U dev){return 9;}
static void stock_rx(U dev,U n,B *p){
    assert(dev==(U)device && n<=1514);
    if(!p)lan_buffer(dst);else{assert(p==dst);handed++;
#ifdef UT_SCENARIOS
        on_rx(p,n);
#endif
    }
}
static int lan_send(B*,U);
static B second[1514];
static U inject;
static void stock_tx(U dev,B *p){
    assert(dev==(U)device && p);acks++;
#ifdef UT_SCENARIOS
    on_tx(p);
#endif
    if(inject){
        U n=inject;inject=device[15]=device[17]=0;
        assert(!lan_send(second,n));
    }
}
static U stock_next(void){calls++;return 37;}
""" + s + r"""
#ifndef UT_SCENARIOS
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
        clockval-=500;
        // Keep this single-frame case independent of the paired trial.
        device[15]=device[17]=0;lan_final();
        assert(stats[0]==1000 && stats[3]==0x00000001);
        assert(convert(list[8+26],!mode)==1000 && convert(list[8+29],!mode)==0x00000001);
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
#ifdef UT_PAIR
        iface=(U)device;closing=0;acks=0;seq=4;
        memset(send,0x21,100);memset(second,0x32,sizeof second);
        assert(!lan_send(send,100));
        device[15]=(U)node;device[17]=1;node[6]=inject=408;
        ctx[0xfd8/4]=510;lan_final();
        assert(!acks && inject==408 && !prefix);
        ctx[0xfd8/4]=3;lan_final();
        assert(acks==1 && amount==512 && prefix==102 && total==410 && !inject);
        assert(convert(list[8],!mode)==0x00642121);
        assert(convert(list[8+25],!mode)==0x21210198);
        assert(convert(list[8+127],!mode)==0x32323232);
        U copy[140];memcpy(copy,list,sizeof copy);
        memset(send,0xff,100);lan_final();assert(!memcmp(list,copy,sizeof copy));
        response(0x10004,0,2);lan_complete();lan_complete();
        assert(!prefix && !total && acks==2);
        // A different descriptor surfaced. Send only the frozen first frame.
        assert(!lan_send(send,100));device[15]=(U)node;device[17]=1;
        node[6]=80;inject=800;lan_final();
        assert(amount==102 && prefix==102 && total==802);
        response(0x10005,0,2);lan_complete();assert(!sent && !prefix && acks==3);
        lan_final();assert(amount==512);response(0x10006,0,2);lan_complete();
        lan_final();assert(amount==290);response(0x10007,0,2);lan_complete();
        assert(!total && acks==4);
        // Close while the second frame still spans polls. Both original
        // descriptors can disappear before a retransmit.
        assert(!lan_send(send,100));device[15]=(U)node;device[17]=1;
        node[6]=inject=800;lan_final();
        assert(acks==5 && amount==512 && prefix==102 && total==802);
        assert((stats[3]&0xc00000)==0xc00000);
        memcpy(copy,list,sizeof copy);
        lan_close(iface);memset(second,0x76,sizeof second);memset(send,0x65,sizeof send);
        lan_final();assert(!memcmp(copy,list,sizeof copy));
        response(0x10008,512,2);lan_complete();
        assert(!prefix && sent==410 && acks==5 && handed==3);
        lan_final();assert(op==3 && !amount);
        response(0x10009,0,3);lan_complete();assert(!iface && !op);
        total=sent=0; // lan_open resets the aborted frame on reopen.
#endif
    }
    puts("UT DMA busy, invalid replies, wrap, completion, fallback, close and both byte orders passed");
}
#else
#include "tests/ut_scenarios.h"
#endif
"""
def run_dma(d):
    exe = d + "/dma"
    options = [[], ["-DM2W_LOW_RAM"]]
    if custom:
        options = [["-DM2W_LOW_RAM","-DUT_SCENARIOS"]]
    else:
        options += [["-DM2W_LOW_RAM","-DUT_SCENARIOS",f"-DUT_BATCH_MAX={n}"] for n in (1,2,3,4)]
    for flags in options:
        subprocess.run(["gcc", *flags, "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-O2", "-no-pie", "-Wno-pointer-to-int-cast",
                    "-Wno-int-to-pointer-cast", "-x", "c", "-", "-o", exe],
                   input=source, text=True, check=True, cwd=root)
        subprocess.run([exe], check=True)


class DmaTest(unittest.TestCase):
    def test_driver(self):
        with tempfile.TemporaryDirectory() as d:
            run_dma(d)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
