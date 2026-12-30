// Header-only Maple2WiFi transport. The application owns Maple scheduling.
// Bus callback sends count host-order words with command 0x80 to port D,
// returning a 1024-byte DMA response (header included) or NULL on timeout.
#pragma once
#include <stdint.h>
#include <stddef.h>
#define M2W_TRANSFER_DEFAULT 0u
#define M2W_TRANSFER_MIN 128u
#define M2W_TRANSFER_MAX 1012u
typedef const volatile uint32_t *(*m2w_bus_fn)(void *,uint32_t *,unsigned);
typedef struct {
    m2w_bus_fn bus;
    void *context;
    unsigned version,id,seq,bytes,retries;
    uint32_t request[255];
} m2w_link;

static inline int m2w_size_valid(unsigned n){
    return n>=M2W_TRANSFER_MIN && n<=M2W_TRANSFER_MAX && !(n&3);
}
static inline unsigned m2w_get_transfer_size(const m2w_link *s){return s->bytes;}

// A failed transaction with no ACK makes the cursor ambiguous. Invalidate the
// session and require a fresh ID. Local argument errors never touch the bus.
static inline int m2w_transaction(m2w_link *s,unsigned op,unsigned field,
                                  const uint8_t *tx,uint8_t *rx,unsigned cap){
    int sizing=op==1 || op==4;
    if(!s->bus || (op!=1 && !s->bytes) || op<1 || op>5)return -1;
    if(sizing && field && !m2w_size_valid(field))return -1;
    if(op==5 && s->version!=10)return -1;
    unsigned len=(op==2 || op==5)?field:0;
    unsigned need=op==5?(len?len:4):op==2?s->bytes:0;
    if(len>s->bytes || (len && !tx) || (need && (!rx || cap<need)))return -1;
    uint32_t *q=s->request;
    q[0]=s->id<<16|s->seq;
    q[1]=op<<24|field<<8|s->version;
    unsigned words=(len+3)/4;
    for(unsigned i=0;i<words;i++)q[i+2]=0;
    for(unsigned i=0;i<len;i++)q[i/4+2]|=(uint32_t)tx[i]<<(24-8*(i%4));
    for(unsigned attempt=0;attempt<(op==1?300u:30u);attempt++){
        if(attempt)s->retries++;
        const volatile uint32_t *r=s->bus(s->context,q,2+words);
        if(!r || (r[0]&0xffffff)!=0xe0c081 || r[1]!=q[0] ||
           (r[2]&0xff0000ff)!=(op<<24|s->version))continue;
        unsigned n=(r[2]>>8)&65535;
        if(sizing){
            if((r[0]>>24)!=2 || !m2w_size_valid(n))continue;
            s->bytes=n;
        }else{
            if(n>need || (op==5 && n!=need) || (r[0]>>24)!=2+(n+3)/4)continue;
            for(unsigned i=0;i<n;i++)rx[i]=(uint8_t)(r[3+i/4]>>(24-8*(i%4)));
            if(op==3)s->bytes=0;
        }
        s->seq=(s->seq+1)&65535;
        return (int)n;
    }
    s->bytes=0;
    return -1;
}
static inline int m2w_begin(m2w_link *s,m2w_bus_fn bus,void *ctx,unsigned id,
                            unsigned version,unsigned request){
    if(!id || id>65535 || (version!=10 && version!=11))return -1;
    s->bus=bus;s->context=ctx;s->id=id;s->version=version;
    s->seq=s->bytes=s->retries=0;
    return m2w_transaction(s,1,request,NULL,NULL,0);
}
static inline int m2w_open(m2w_link *s,m2w_bus_fn bus,void *ctx,unsigned id,unsigned request){
    return m2w_begin(s,bus,ctx,id,10,request);
}
static inline int m2w_set_transfer_size(m2w_link *s,unsigned request){
    return m2w_transaction(s,4,request,NULL,NULL,0);
}
static inline int m2w_exchange(m2w_link *s,const uint8_t *tx,unsigned n,uint8_t *rx,unsigned cap){
    return m2w_transaction(s,2,n,tx,rx,cap);
}
static inline int m2w_close(m2w_link *s){
    return m2w_transaction(s,3,0,NULL,NULL,0);
}
