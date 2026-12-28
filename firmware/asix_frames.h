// ASIX full-speed vendor interfaces. All wire integers are little endian.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { AX_FRAME_MAX=1518, AX_TX_MAX=1536 };
typedef void (*ax_sink)(const uint8_t *,unsigned);
static unsigned ax_u16(const uint8_t *p){return p[0]+256u*p[1];}
static uint32_t ax_u32(const uint8_t *p){return ax_u16(p)|(ax_u16(p+2)<<16);}
static void ax_write32(uint8_t *p,uint32_t v){
    for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));
}
// Caller supplies the payload at offset 4 (legacy) or 8 (D).
static unsigned ax_wrap(uint8_t *p,unsigned n,bool modern){
    if(n<14 || n>AX_FRAME_MAX)return 0;
    unsigned h=modern?8:4;
    if(n<60){memset(p+h+n,0,60-n);n=60;}
    if(modern){
        unsigned end=(n+15)&~7u;
        ax_write32(p,n|(((n+(n>>8))&127u)<<21));
        ax_write32(p+4,0);
        memset(p+h+n,0,end-n-h);
        return end;
    }
    ax_write32(p,n|((~n)<<16));
    if((n+4)%64==0){ax_write32(p+n+4,0xffff0000u);return n+8;}
    return n+4;
}

typedef struct {unsigned have,need;uint8_t frame[AX_FRAME_MAX+4];} ax_partial;
static bool ax_legacy_rx(ax_partial *s,const uint8_t *p,unsigned n,ax_sink sink){
    while(n){
        unsigned want=(s->need?s->need:4)-s->have;
        unsigned k=n<want?n:want;
        memcpy(s->frame+s->have,p,k);p+=k;n-=k;s->have+=k;
        if(!s->need && s->have==4){
            unsigned size=ax_u16(s->frame)&2047;
            if(((ax_u16(s->frame+2)^size)&2047)!=2047 ||
               (size && size<14) || size>AX_FRAME_MAX){
                s->have=0;return false;
            }
            s->need=4+((size+1)&~1u);
        }
        if(s->need && s->have==s->need){
            if(s->need>4)sink(s->frame+4,ax_u16(s->frame)&2047);
            s->have=s->need=0;
        }
    }
    return true;
}
static bool ax_modern_rx(const uint8_t *p,unsigned n,ax_sink sink){
    if(n<16 || n%8)return false;
    uint32_t trailer=ax_u32(p+n-8);
    unsigned count=trailer&8191,off=trailer>>13;
    if(!count || off%8 || off>n-8 || count>(n-8-off)/8 ||
       (n-8-off-8*count)%16)return false;
    unsigned at=0;
    for(unsigned i=0;i<count;i++){
        uint32_t desc=ax_u32(p+off+8*i);
        unsigned len=(desc>>16)&32767,span=(len+7)&~7u;
        if(span>off-at)return false;
        if((desc&0x80000800u)==0x800 && len>=14 && len<=AX_FRAME_MAX)
            sink(p+at,len);
        at+=span;
    }
    return true;
}
