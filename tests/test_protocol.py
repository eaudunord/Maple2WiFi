# Compile the actual transport functions against host memory in place of SH4 registers.
from pathlib import Path
import subprocess,tempfile
s=Path('game/maple.c').read_text()
s=s.replace('#define REG(a) (*(volatile U *)(a))','''
static U list[3072],ctxbuf[1200],mode;
#define REG(a) ((a)==0x8c53b168?(U)ctxbuf:(a)==0xa05f6ce8?mode:*(U*)(a))
''').replace('((U)dma|0x20000000)','dma').replace('TIMER(1,pump);','').replace('TIMER(0,0);','')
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
int main(void){
    dummy[5]=(U)api;
    ctxbuf[0xfcc/4]=(U)list; ctxbuf[0xfd8/4]=3;
    ctxbuf[0x10a8/4]=(U)list;ctxbuf[0x10ac/4]=(U)(list+3072);
    for(mode=0;mode<2;mode++){
        assert(!dte_open(dummy));
        for(U iter=0;iter<66000;iter++){
            finalize();
            assert(!(list[0]>>31));
            U len=4+4*(list[3]&255);
            B q[204]={0};
            for(U i=0;i<len;i++)q[i]=order(list[5+i/4],!mode)>>(24-8*(i&3));
            assert(q[0]*4+4==len && q[1]==0xc0 && q[2]==0xe0 && q[3]==0x80);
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
    subprocess.run(['gcc','-I.','-O2','-no-pie','-Wno-pointer-to-int-cast','-Wno-int-to-pointer-cast','-x','c','-','-o',exe],input=s,text=True,check=True)
    subprocess.run([exe],check=True)
