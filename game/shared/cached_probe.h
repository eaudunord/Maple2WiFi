// Research only. No catalog route until lifecycle and storage are verified.
// Cached Katana Open + 450 SetEvent layout with the shorter G2 ID probe.
#pragma once
#include "install.h"
static int cached_plan(const uint8_t *x,unsigned n,Plan *p){
    const unsigned base=0x8c010000;
    memset(p,0,sizeof(*p));
    if(n<SLOT || n>LIMIT)return 0;
    p->base=base;
    unsigned ids=0,models=0;
    for(unsigned i=0;i<=n-4;i+=4){
        unsigned v=rd(x+i);
        if(i>=114 && n-i>=12 && v==base+i-114 &&
           rd(x+i+4)==v+330 && rd(x+i+8)==v+450){
            unsigned o=i-114;
            if(!matches(x,n,o,110,0x339ea7df) || !matches(x,n,o+330,46,0x2ed4ab79)
               || !matches(x,n,o+450,32,0x482a7dfd) || !matches(x,n,o+302,8,0x400d229f)
               || !matches(x,n,o+356,6,0x2832e48e) || !unique(&p->table,i))return 0;
            unsigned timer=rd(x+o+418);
            if(timer<base || timer%2 || !matches(x,n,timer-base,32,0x33036e9e))return 0;
            p->timer=timer;
        }
        if(v==0x901dd313 && matches(x,n,i,68,0x58e739a6)){
            if(i<6856 || n-i<84 || rd(x+i-6856)!=base+i || rd(x+i-6248)!=base+i ||
               rd(x+i-5996)!=base+i || !matches(x,n,i-6092,18,0x04692be6) ||
               !unique(&p->finalizer,i-5996))return 0;
            unsigned ctx=rd(x+i+80);
            if(ctx<base+n || ctx>base+0xfefffc || ctx%4)return 0;
            p->context=ctx;
        }
        if(v==0xa0600004){
            models++;
            if(i<428 || n-i<12 || rd(x+i+8)!=0xa0600000 ||
               !matches(x,n,i-428,154,0xeadabc46) ||
               !users(x,i,426,0) || !users(x,i+4,424,400) || !users(x,i+8,400,0)
               || !unique(&p->probe,i+4))return 0;
            unsigned fn=rd(x+i+4);
            if(fn<base || fn%2 || !matches(x,n,fn-base,52,0xf01d1f32))return 0;
        }
        if(v==0xa0600000){
            ids++;
            if(i>=114 && matches(x,n,i-114,24,0x053ff8c7) &&
               (!users(x,i,114,102) || !unique(&p->country,i)))return 0;
        }
        if(v==0xd055 && matches(x,n,i,SLOT,0x5480e8ca) && !unique(&p->block,i))return 0;
    }
    if(ids!=2 || models!=1 || !p->probe || !p->country || !p->table || !p->finalizer ||
       !p->block || p->country==p->probe+4)return 0;
    p->start=(p->block+31)&~31u;
    if(p->start+DRIVER_BYTES>p->block+SLOT)return 0;
    unsigned at[]={p->table-114,p->finalizer-860,p->probe-432,p->country-114,
                   p->block,p->timer-base,rd(x+p->probe)-base};
    unsigned len[]={482,6940,440,118,SLOT,32,52};
    for(unsigned i=0;i<COUNT(at);i++)for(unsigned j=0;j<i;j++)
        if(at[i]<at[j]+len[j] && at[j]<at[i]+len[i])return 0;
    return 1;
}
