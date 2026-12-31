// Native application Ethernet over Maple protocol 10. C11, no allocation.
#pragma once
#include "m2w_bulk.h"
#include <stdatomic.h>
#include <string.h>

#define M2W_FRAME_MAX 1514u
#define M2W_TX_BYTES 8192u
#define M2W_BUSY (-2)
typedef void (*m2w_input_fn)(void *ctx, const uint8_t *frame, unsigned size);

typedef struct {
    m2w_link link;
    m2w_input_fn input;
    void *ctx;
    // One serialized producer, one polling consumer. Publish complete records.
    atomic_uint head, tail;
    uint8_t queue[M2W_TX_BYTES];
    uint8_t tx[M2W_TRANSFER_MAX], rx[M2W_TRANSFER_MAX];
    _Alignas(4) uint8_t record[M2W_FRAME_MAX+2];
    unsigned have;
} m2w_eth;

static inline int m2w_eth_open(m2w_eth *e, m2w_bus_fn bus, void *bus_ctx,
                               unsigned id, unsigned bytes, m2w_input_fn input, void *ctx) {
    if(!e || !bus || !input || !id || id>65535 || (bytes && !m2w_size_valid(bytes))) return -1;
    atomic_init(&e->head,0);
    atomic_init(&e->tail,0);
    e->input=input;
    e->ctx=ctx;
    e->have=0;
    return m2w_open(&e->link,bus,bus_ctx,id,bytes);
}

// Copies the entire frame or nothing. Excludes the Ethernet FCS.
static inline int m2w_eth_send(m2w_eth *e, const uint8_t *p, unsigned n) {
    if(!p || n<14 || n>M2W_FRAME_MAX) return -1;
    unsigned h=atomic_load_explicit(&e->head,memory_order_relaxed);
    unsigned t=atomic_load_explicit(&e->tail,memory_order_acquire);
    if(h-t>M2W_TX_BYTES-n-2) return M2W_BUSY;
    e->queue[h++%M2W_TX_BYTES]=(uint8_t)(n>>8);
    e->queue[h++%M2W_TX_BYTES]=(uint8_t)n;
    unsigned pos=h%M2W_TX_BYTES, first=M2W_TX_BYTES-pos;
    if(first>n) first=n;
    memcpy(e->queue+pos,p,first);
    memcpy(e->queue,p+first,n-first);
    atomic_store_explicit(&e->head,h+n,memory_order_release);
    return 0;
}

static inline int m2w_eth_poll(m2w_eth *e) {
    unsigned grant=m2w_get_transfer_size(&e->link);
    if(!grant) return -1;
    unsigned t=atomic_load_explicit(&e->tail,memory_order_relaxed);
    unsigned n=atomic_load_explicit(&e->head,memory_order_acquire)-t;
    if(n>grant) n=grant;
    for(unsigned i=0;i<n;i++) e->tx[i]=e->queue[(t+i)%M2W_TX_BYTES];
    int got=m2w_exchange(&e->link,e->tx,n,e->rx,sizeof e->rx);
    if(got<0) return -1;
    atomic_store_explicit(&e->tail,t+n,memory_order_release);
    for(int i=0;i<got;i++) {
        e->record[e->have++]=e->rx[i];
        if(e->have<2) continue;
        unsigned len=256u*e->record[0]+e->record[1];
        if(len<14 || len>M2W_FRAME_MAX) {
            // No delimiter exists to resynchronize a corrupt byte stream.
            e->link.bytes=0;
            return -1;
        }
        if(e->have==len+2) {
            e->input(e->ctx,e->record+2,len);
            e->have=0;
        }
    }
    return got;
}
