#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#define MAX_DATA 192
#define CAP 16384
typedef struct { atomic_uint head, tail; uint8_t data[CAP]; } ring;
static ring up,down;
// Core 0 owns both baselines and samples its own ends of the rings.
static unsigned tx_base,rx_base;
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
// Only session transitions on core 0 touch both sides of a ring. Serialize
// them with the bus handler. Core 1 never waits: the console retries a miss.
static atomic_flag transition=ATOMIC_FLAG_INIT;
static void lock_session(void){
    while(atomic_flag_test_and_set(&transition)){}
}
static void unlock_session(void){atomic_flag_clear(&transition);}
static void reset_stream(void){
    lock_session();
    online=0;
    up.tail=up.head;
    down.tail=down.head;
    tx_base=up.tail;
    rx_base=down.head;
    unlock_session();
}
static void disconnect_session(unsigned token){
    lock_session();
    if(desired==token)desired=0;
    if(online==token)online=0;
    unlock_session();
}
static unsigned requested_session(uint32_t now){
    unsigned token=desired;
    if(token && (int32_t)(now-last_poll)>10000000){
        lock_session();
        if(desired==token && (int32_t)(now-last_poll)>10000000)desired=0;
        token=desired;
        unlock_session();
    }
    return token;
}

// Wire bytes follow the Maple header, in most significant byte order.
// Internal tokens distinguish restarts that reuse a 16-bit game session ID.
static uint8_t reply[12+MAX_DATA],previous[12+MAX_DATA];
static unsigned cached,session,expected,generation;
static unsigned process_frame(const uint8_t *q,unsigned size,unsigned now){
    if(size<12 || q[0]*4u+4!=size || q[1]!=0xc0 || q[2]!=0xe0 || q[3]!=0x80)return 0;
    unsigned id=q[4]*256u+q[5], seq=q[6]*256u+q[7];
    unsigned op=q[8],n=q[9],credit=q[10];
    if(!id || q[11]!=1 || n>MAX_DATA || credit>MAX_DATA ||
       size!=12+((n+3)&~3u) || op<1 || op>3 || (op!=2 && (n || credit)) ||
       (op==1 && seq))return 0;
    if(op==1 && (id!=session || !desired || (cached && previous[8]!=1))){
        session=id; expected=cached=0;
        if(!++generation)++generation;
        last_poll=now;
        desired=generation;
    }
    if(id!=session)return 0;
    if(cached && seq==((expected-1)&65535)){
        if((op!=3 && (!desired || online!=desired)) ||
           previous[0]!=q[0] || memcmp(previous,q,size))return 0;
        last_poll=now;
        return cached;
    }
    if(!desired || seq!=expected || (!cached && op!=1))return 0;
    last_poll=now;
    if(online!=desired)return 0;
    if(op==3){
        // Once CLOSE arrives the game grants no more receive credit. Free
        // space so the network side can drain any final outgoing bytes.
        down.tail=down.head;
        if(used(&up))return 0;
    }
    if(used(&up)+n>CAP)return 0;
    memcpy(previous,q,size);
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

static unsigned exchange_frame(const uint8_t *q,unsigned size,unsigned now){
    if(atomic_flag_test_and_set(&transition))return 0;
    unsigned result=process_frame(q,size,now);
    unlock_session();
    return result;
}
