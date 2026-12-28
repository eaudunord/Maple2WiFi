// One Katana library layout. All offsets below are relative to library
// signatures, never to the start of a particular game's executable.
#pragma once
#include <stdint.h>
#include <string.h>
#include "driver.h"

#define BASE 0x0c010000u
#define SLOT 3988u
#define LIMIT (6u*1024*1024)
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
typedef struct {
    char disc[17], product_version[17];
    uint32_t bytes, crc;
} Release;
static const Release allowed[] = {
    {"44A2 GD-ROM1/1  ", "MK-51171  V1.000", 2307169, 0x0198974f},
    {"3DC7 GD-ROM1/2  ", "T13306M   V1.000", 2490737, 0xdf5b81bf},
    {"3DC7 GD-ROM2/2  ", "T13306M   V1.000", 3127089, 0x8d1dfad2}
};
static const Release *identify(const uint8_t *ip) {
    if(memcmp(ip,"SEGA SEGAKATANA ",16) || memcmp(ip+96,"1ST_READ.BIN    ",16))return NULL;
    for(unsigned i=0;i<COUNT(allowed);i++)
        if(!memcmp(ip+32,allowed[i].disc,16) && !memcmp(ip+64,allowed[i].product_version,16))
            return allowed+i;
    return NULL;
}
static uint32_t crc(const uint8_t *p,unsigned n) {
    static const uint32_t t[16]={0,0x1db71064,0x3b6e20c8,0x26d930ac,
        0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,0xedb88320,0xf00f9344,
        0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
    uint32_t v=~0u;
    while(n--){
        v ^= *p++;
        v=(v>>4)^t[v&15];
        v=(v>>4)^t[v&15];
    }
    return ~v;
}
// SH-4 longword loads require alignment. Open starts on a halfword.
static uint32_t rd(const uint8_t *p) {
    return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;
}
static void wr(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
typedef struct {
    unsigned base,table,finalizer,probe,block,start,timer,context,country,model;
} Plan;
static int matches(const uint8_t *x,unsigned n,unsigned i,unsigned len,uint32_t hash) {
    return i<=n && len<=n-i && crc(x+i,len)==hash;
}
static int unique(unsigned *where,unsigned i) {
    if(*where || !i)return 0;
    *where=i;
    return 1;
}
// Validate the PC-relative MOV.L users of the G2 helper pointer. Its only
// consumers must be the pair of one-byte ID reads in the inspected routine.
static int users(const uint8_t *x,unsigned literal,unsigned first,unsigned second) {
    unsigned seen=0;
    for(unsigned i=literal>1024?literal-1024:0;i<literal;i+=2){
        if((x[i+1]>>4)==13 && ((i+4)&~3u)+4*x[i]==literal) {
            if(i!=literal-first && (!second || i!=literal-second))return 0;
            seen++;
        }
    }
    return seen==(second?2u:1u);
}
static int layout(const uint8_t *x,unsigned n,Plan *p,unsigned base) {
    const int direct=base==0x8c010000u;
    memset(p,0,sizeof(*p));
    if(n<SLOT || n>LIMIT)return 0;
    p->base=base;
    for(unsigned i=0;i<=n-4;i+=4){
        uint32_t v=rd(x+i);
        // The three consecutive DTE pointers point to Open, Close, SetEvent.
        if(direct && i>=114 && n-i>=432 && v==base+i-114 &&
           rd(x+i+4)==v+330 && rd(x+i+8)==v+384){
            unsigned o=i-114;
            if(!matches(x,n,o,110,0x339ea7df) || !matches(x,n,o+330,46,0x3b7b5ee4)
               || !matches(x,n,o+384,32,0x482a7dfd) || !matches(x,n,o+302,8,0x7f4e9f43)
               || !matches(x,n,o+356,6,0xe4c2321d))continue;
            unsigned timer=rd(x+o+542);
            if(timer<base || timer%2 || !matches(x,n,timer-base,32,0x33036e9e))continue;
            if(!unique(&p->table,i))return 0;
            p->timer=timer;
        }
        if(!direct && i>=114 && i+12<=n && v==BASE+i-114 && rd(x+i+4)==v+330 && rd(x+i+8)==v+450){
            unsigned o=i-114;
            if(!matches(x,n,o,110,0x339ea7df) || !matches(x,n,o+330,46,0x2ed4ab79)
               || !matches(x,n,o+450,32,0x482a7dfd) || !matches(x,n,o+302,8,0x400d229f)
               || !matches(x,n,o+356,6,0x2832e48e))continue;
            unsigned timer=rd(x+o+418);
            if(timer<BASE || timer%2 || !matches(x,n,timer-BASE,32,0x33036e9e))continue;
            if(!unique(&p->table,i))return 0;
            p->timer=timer;
        }
        if(v==0x901dd313 && i>=6856 && 84<=n-i && matches(x,n,i,68,0x58e739a6)){
            // The third pointer is the EOL call after the normal list loop.
            unsigned f=i-5996;
            if(rd(x+i-6856)!=base+i || rd(x+f)!=base+i || rd(x+i-6248)!=base+i
               || !matches(x,n,f-96,18,0x04692be6))continue;
            unsigned ctx=rd(x+i+80);
            if(ctx<base+n || ctx>base+0xfefffc || ctx%4 || !unique(&p->finalizer,f))return 0;
            p->context=ctx;
        }
        if(direct){
            // Both country/model accesses share one literal, no helper probe.
            if(v==0xa0600004)return 0;
            if(v==0xa0600000 && (i<100 || !matches(x,n,i-100,24,0x69332b19)
               || !users(x,i,100,88) || !unique(&p->country,i)))return 0;
        }else{
            if(v==0xa0600004 && i>=432 && 12<=n-i && rd(x+i+8)==0xa0600000
               && matches(x,n,i-432,154,0xcb70b1e9)){
                unsigned read_fn=rd(x+i+4);
                if(read_fn<BASE || read_fn%2 || !matches(x,n,read_fn-BASE,52,0xf01d1f32)
                   || !users(x,i+4,428,404) || !unique(&p->probe,i+4))return 0;
            }
            // Direct reads must have exactly the expected MOV.L consumers.
            if(v==0xa0600000 && i>=114 && matches(x,n,i-114,24,0x053ff8c7)
               && (!users(x,i,114,102) || !unique(&p->country,i)))return 0;
            if(v==0xa0600004 && i>=192 && matches(x,n,i-192,12,0x298a3038)
               && (!users(x,i,192,0) || !unique(&p->model,i)))return 0;
        }
        if(v==0xd055 && matches(x,n,i,SLOT,0x5480e8ca) && !unique(&p->block,i))return 0;
    }
    if(!p->table || !p->finalizer || (!direct && !p->probe) || !p->country || !p->block)return 0;
    p->start=(p->block+31)&~31u;
    if(p->start+DRIVER_BYTES>p->block+SLOT)return 0;
    const unsigned at[]={p->table,p->finalizer,p->probe,p->block,p->country,p->model};
    const unsigned len[]={12,4,4,SLOT,4,4};
    for(unsigned i=0;i<COUNT(at);i++)for(unsigned j=0;j<i;j++)
        if(at[i] && at[j] && at[i]<at[j]+len[j] && at[j]<at[i]+len[i])return 0;
    return 1;
}
static int discover(const uint8_t *x,unsigned n,Plan *p){
    return layout(x,n,p,BASE);
}
static int publish(uint8_t *x,const Plan *p) {
    const uint32_t val[]={p->base+p->start,p->timer,p->context};
    for(unsigned i=0;i<COUNT(relocs);i++)
        wr(x+p->start+relocs[i].pos,val[relocs[i].kind]+relocs[i].delta);
    for(unsigned i=0;i<3;i++)wr(x+p->table+4*i,val[0]+entry[i]);
    wr(x+p->finalizer,val[0]+entry[3]);
    if(p->probe)wr(x+p->probe,val[0]+entry[4]);
    wr(x+p->country,val[0]+IDENTITY_OFFSET);
    if(p->model)wr(x+p->model,val[0]+IDENTITY_OFFSET+1);
    return 1;
}

#ifndef M2W_STREAM
static int apply_plan(uint8_t *x,const Plan *p){
    memset(x+p->block,0,SLOT);
    memcpy(x+p->start,driver,sizeof(driver));
    return publish(x,p);
}
static int install(uint8_t *x,unsigned n,const Release *r,Plan *p) {
    if(!r || n!=r->bytes || n>LIMIT || crc(x,n)!=r->crc || !discover(x,n,p))return 0;
    return apply_plan(x,p);
}
#endif
