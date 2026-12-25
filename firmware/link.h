#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#define MAX_DATA 192
#define CAP 16384
typedef struct { atomic_uint head, tail; uint8_t data[CAP]; } ring;
static ring up,down;
static atomic_uint desired,online,last_poll;
static unsigned used(ring *r){return r->head-r->tail;}
static void put(ring *r,const uint8_t *p,unsigned n){
    unsigned i=r->head;
    while(n--) r->data[i++&(CAP-1)]=*p++;
    r->head=i;
}
static void take(ring *r,uint8_t *p,unsigned n){
    unsigned i=r->tail;
    while(n--) *p++=r->data[i++&(CAP-1)];
    r->tail=i;
}
// Wire bytes follow the Maple header, in most significant byte order.
static uint8_t reply[12+MAX_DATA];
static unsigned cached,session,expected;
static unsigned exchange_frame(const uint8_t *q,unsigned size,unsigned now){
    unsigned id=q[4]*256u+q[5], seq=q[6]*256u+q[7];
    unsigned op=q[8],n=q[9],credit=q[10];
    if(size<12 || !id || q[11]!=1 || n>MAX_DATA || credit>MAX_DATA ||
       size!=12+((n+3)&~3u) || op<1 || op>3 || (op!=2 && n)) return 0;
    if(op==1 && !seq && (id!=session || (!desired && expected!=1))){
        session=id; expected=cached=0;
        last_poll=now;
        desired=id;
    }
    if(id!=session) return 0;
    last_poll=now;
    if(cached && seq==((expected-1)&65535)) return cached;
    if(seq!=expected || online!=id || desired!=id || used(&up)+n>CAP) return 0;
    if((op==1 && seq) || (op==3 && used(&up))) return 0;
    put(&up,q+12,n);
    unsigned m=op==2?used(&down):0;
    if(m>credit)m=credit;
    unsigned padded=(m+3)&~3u;
    reply[0]=2+padded/4; reply[1]=0xe0; reply[2]=0xc0; reply[3]=0x81;
    memcpy(reply+4,q+4,8); reply[9]=m;
    memset(reply+12,0,padded);
    take(&down,reply+12,m);
    expected=(expected+1)&65535;
    if(op==3)desired=0;
    return cached=12+padded;
}
