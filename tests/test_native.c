// Reuse the DMA model and production Pico link from the bulk test.
#define main bulk_suite
#include "test_bulk.c"
#undef main
#include "../sdk/include/maple2wifi.h"
static m2w_eth iface;
static unsigned received;
static uint8_t frames[5][1514];
static unsigned lengths[]={125,1514,14,513,1499};

static void accept_frame(void *arg,const uint8_t *frame,unsigned n) {
    assert(arg==&iface && received<5 && lengths[received]==n);
    assert(!memcmp(frame,frames[received],n));
    received++;
}

int main(void) {
    uint8_t wire[8192],readback[8192];
    unsigned total=0;
    for(unsigned i=0;i<5;i++) {
        unsigned n=lengths[i];
        for(unsigned j=0;j<n;j++) frames[i][j]=i*31+j;
        wire[total++]=n>>8;
        wire[total++]=n;
        memcpy(wire+total,frames[i],n);
        total+=n;
    }
    for(unsigned grant=128;grant<=1012;grant+=4) {
        assert(m2w_eth_open(&iface,bus,NULL,grant,grant,accept_frame,&iface)==(int)grant);
        // Force both physical and 32-bit cursor wrap.
        iface.head=iface.tail=UINT32_MAX-127;
        received=0;
        assert(m2w_eth_send(&iface,frames[0],13)==-1);
        assert(m2w_eth_send(&iface,frames[0],1515)==-1);
        for(unsigned j=0;j<5;j++) assert(!m2w_eth_send(&iface,frames[j],lengths[j]));
        put(&down,wire,total);
        drop_once=1;
        assert(m2w_eth_poll(&iface)==(int)grant);
        assert(m2w_set_transfer_size(&iface.link,512)==512);
        while(used(&down)) assert(m2w_eth_poll(&iface)>0);
        assert(received==5 && !iface.have && used(&up)==total);
        take(&up,readback,total);
        assert(!memcmp(wire,readback,total));
        assert(iface.head==iface.tail);
        assert(!m2w_close(&iface.link));
    }
    assert(m2w_eth_open(&iface,bus,NULL,77,0,accept_frame,&iface)==512);
    for(int i=0;i<5;i++) assert(!m2w_eth_send(&iface,frames[1],1514));
    unsigned h=iface.head;
    assert(m2w_eth_send(&iface,frames[1],1514)==M2W_BUSY && h==iface.head);
    offline=1;
    assert(m2w_eth_poll(&iface)<0 && !iface.tail);
    offline=0;
    assert(m2w_eth_open(&iface,bus,NULL,78,0,accept_frame,&iface)==512);
    assert(!iface.have && !iface.head);
    put(&down,(const uint8_t *)"\xff\xff",2);
    assert(m2w_eth_poll(&iface)<0 && !iface.link.bytes);
    puts("Native Ethernet passed all 222 sizes, split headers, retries, resize, wrap, backpressure and malformed lengths");
}
