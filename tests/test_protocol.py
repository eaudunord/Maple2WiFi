# Compile the actual transport functions against host memory in place of SH4 registers.
from pathlib import Path
import subprocess,tempfile
s='''#ifdef M2W_TIMING
static unsigned measure_game=1,now_ticks=0xffffffff;
#define M2W_CLOCK now_ticks
#endif
'''+Path('game/maple.c').read_text()
s=s.replace('#define REG(a) (*(volatile U *)(a))','''
static U list[3072],ctxbuf[1200],mode;
#define REG(a) ((a)==CONTEXT?(U)ctxbuf:(a)==0xa05f6ce8?mode:*(U*)(a))
''').replace('((U)dma|DMA_ALIAS)','dma').replace('TIMER(1,pump);','').replace('TIMER(0,0);','')
s='\n'.join(l for l in s.splitlines() if '__asm__' not in l)
s+=r'''
#include <assert.h>
#include <stdio.h>
#define session fw_session
#define credit fw_credit
#include "firmware/link.h"
#undef session
#undef credit
static U dummy[6],api[2];
static U accepted,produced,consumed,limit;
static U *game_get(Transfer *t){
    accepted=min(limit,t->len);
    for(U j=0;j<accepted;j++)t->buf[j]=(B)produced++;
    return &accepted;
}
static U *game_put(Transfer *t){
    accepted=min(limit,t->len);
    for(U j=0;j<accepted;j++)assert(t->buf[j]==(B)consumed++);
    return &accepted;
}
static void short_io(void){
    state=2;put=game_put;get=game_get;
    rx.r=tx.r=tx.w=501;rx.w=rx.r+512;
    for(U i=0;i<512;i++)rx.data[(501+i)&511]=(B)i;
    pump();assert(rx.r==501 && tx.w==501);
    limit=7;
    for(U i=0;i<25;i++)pump();
    assert(consumed==512 && produced==512 && tx.w-tx.r==512);
    for(U i=0;i<512;i++)assert(tx.data[(501+i)&511]==(B)i);
    tx.r+=3;pump();assert(produced==515 && tx.w-tx.r==512);
    state=0;get=put=NULL;
}
static void recovery(void){
    B q[16]={2,0xc0,0xe0,0x80,0,17,0,0,1,0,0,1};
    assert(!exchange_frame(q,12,1));
    online=desired;
    assert(exchange_frame(q,12,2)==12);
    // An expired OPEN must trigger a fresh network session even after a console reset.
    unsigned old=online;
    assert(requested_session(10000002)==old);
    assert(!requested_session(10000003));
    reset_stream();
    assert(!exchange_frame(q,12,3));
    assert(desired && desired!=old);
    online=desired;
    assert(exchange_frame(q,12,4)==12);
    q[8]=2;q[7]=1;q[0]=3;q[9]=1;q[12]=42;
    up.head=up.tail+CAP;
    assert(!exchange_frame(q,16,4) && flow_busy && expected==1);
    up.tail=up.head;
    put_ring(&down,(const B*)"abc",3);
    assert(exchange_frame(q,16,5)==12);
    assert(flow_zero && used(&down)==3 && flow_down_peak>=3);
    q[12]++;
    assert(!exchange_frame(q,16,6) && used(&up)==1);
    q[12]--;
    assert(exchange_frame(q,16,7)==12 && used(&up)==1);
    assert(flow_retries && used(&down)==3);
    // The game no longer consumes inbound bytes during close.
    down.head=down.tail+CAP;
    q[0]=2;q[7]=2;q[8]=3;q[9]=0;
    assert(!exchange_frame(q,12,8) && !used(&down));
    B b;
    take(&up,&b,1);assert(b==42);
    assert(exchange_frame(q,12,9)==12 && !desired);
    assert(exchange_frame(q,12,10)==12);
    // Malformed, short and busy requests may not disturb the last reply.
    assert(!exchange_frame(q,4,11));
    lock_session();
    assert(!exchange_frame(q,12,11));
    unlock_session();
    q[8]=1;q[7]=0;
    assert(!exchange_frame(q,12,0xfffffff0u));
    unsigned token=desired;
    assert(token && requested_session(20)==token);
    q[5]++;
    assert(!exchange_frame(q,12,25));
    disconnect_session(token);
    assert(desired && desired!=token);
    reset_stream();
}
int main(void){
    short_io();
    recovery();
#ifdef M2W_TIMING
    timing_enabled=1;
#endif
    dummy[5]=(U)api;
    ctxbuf[0xfcc/4]=(U)list; ctxbuf[0xfd8/4]=3;
    ctxbuf[0x10a8/4]=(U)list;ctxbuf[0x10ac/4]=(U)(list+3072);
    for(mode=0;mode<2;mode++){
        assert(!dte_open(dummy));
        for(U iter=0;iter<66000;iter++){
#ifdef M2W_TIMING
            pump_gap=3;rx_delay=2;
#endif
            finalize();
            assert(!(list[0]>>31));
            U len=4+4*(list[3]&255);
            B q[204]={0};
            for(U i=0;i<len;i++)q[i]=order(list[5+i/4],!mode)>>(24-8*(i&3));
            assert(q[0]*4+4==len && q[1]==0xc0 && q[2]==0xe0 && q[3]==0x80);
#ifdef M2W_TIMING
            assert(q[11]==(q[8]==2 && q[9]<=188?2:1));
            now_ticks-=100; pump_gap=9;
            finalize();
            for(U i=0;i<len;i++)assert(q[i]==(B)(order(list[5+i/4],!mode)>>(24-8*(i&3))));
#endif
            if(!iter){
                assert(!exchange_frame(q,len,1));
                online=desired;
            }
            U n=exchange_frame(q,len,2);
            assert(n && n==exchange_frame(q,len,3));
            assert(used(&up)==q[9]);
            B data[192];
            take(&up,data,q[9]);
            assert(!memcmp(q+12,data,q[9]));
            for(U i=0;i<n;i+=4){
                U v=0;
                for(U j=0;j<4;j++)v=v*256+reply[i+j];
                dma[i/4]=order(v,!mode);
            }
            if(iter==65998){dte_close(0);continue;}
            if(iter==65999){assert(q[8]==3);break;}
            U k=iter%193;
            for(U i=0;i<k;i++)data[i]=tx.data[(tx.w+i)&511]=(i+iter)&255;
            tx.w+=k;
            put_ring(&down,data,k);
            if(iter>=2){assert(rx.w-rx.r==(iter-2)%193); U j=0;
                while(rx.r!=rx.w){assert(rx.data[rx.r&511]==((j+iter-2)&255));rx.r++;j++;}}
        }
        finalize();assert(!state && !desired);
    }
    puts("Both DMA byte orders, duplicates, sequence wrap and close passed");
}'''
# Avoid name overlap between two independent processors.
s=s.replace('#include "firmware/link.h"','#define put put_ring\n#include "firmware/link.h"\n#undef put')
with tempfile.TemporaryDirectory() as d:
    exe=d+'/test'
    for defs in ([],["-DALIEN_FRONT"],["-DM2W_TIMING"]):
        subprocess.run(['gcc',*defs,'-I.','-Igame','-O2','-no-pie','-Wno-pointer-to-int-cast','-Wno-int-to-pointer-cast','-x','c','-','-o',exe],input=s,text=True,check=True)
        subprocess.run([exe],check=True)
