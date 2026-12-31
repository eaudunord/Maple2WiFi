// Real application API and firmware transport, joined by a word-order DMA model.
#include <assert.h>
#include <stdio.h>
#define M2W_BBA 1
#define M2W_DCLOAD 1
#include "link.h"
#include "../game/dcload/m2w_bulk.h"

static m2w_link dc;
static unsigned clock_us,drop_once,bad_ack,offline;
static uint8_t payload[1012],rx[1012],check[1012];
static uint32_t answer[256];

static const volatile uint32_t *bus(void *ctx,uint32_t *words,unsigned count){
    (void)ctx;
    uint8_t frame[1024]={0,0xc0,0xe0,0x80};
    assert(count>=2 && count<=255);
    frame[0]=count;
    for(unsigned i=0;i<count;i++){
        uint32_t w=__builtin_bswap32(words[i]);
        memcpy(frame+4+i*4,&w,4);
    }
    clock_us+=16667;
    if(offline)return NULL;
    unsigned n=exchange_frame(frame,4+count*4,clock_us);
    if(desired && desired!=online){
        reset_stream();
        online=desired;
    }
    if(!n)return NULL;
    assert(n<=1024 && n==4+4*reply[0]);
    if(drop_once){drop_once=0;return NULL;}
    for(unsigned i=0;i<n/4;i++){
        uint32_t w;
        memcpy(&w,reply+4*i,4);
        answer[i]=__builtin_bswap32(w);
    }
    if(bad_ack){bad_ack=0;answer[1]^=1;}
    return answer;
}
static void config(void){
    bulk_config c={0};
    assert(bulk_default(c)==512 && bulk_limit(c)==1012 && bulk_grant(c,768)==768);
    assert(!bulk_parse(&c,"","512","0"));
    assert(!bulk_parse(&c,"126","512","1"));
    assert(!bulk_parse(&c,"512","1013","1"));
    assert(!bulk_parse(&c,"129","768","1"));
    assert(!bulk_parse(&c,"512","256","1"));
    assert(!bulk_parse(&c,"512","51x","1"));
    assert(!bulk_parse(&c,"512","512","11"));
    assert(bulk_parse(&c,"128","768","1"));
    assert(bulk_grant(c,1012)==768 && bulk_grant(c,0)==128);
    assert(bulk_parse(&c,"512","768","0") && bulk_grant(c,128)==512);
}
static void sweep(void){
    assert(m2w_open(&dc,bus,NULL,53,0)==512);
    for(unsigned n=128;n<=1012;n+=4){
        drop_once=1;
        assert(m2w_set_transfer_size(&dc,n)==(int)n);
        assert(m2w_get_transfer_size(&dc)==n);
        for(unsigned tail=0;tail<4;tail++){
            unsigned len=n-tail;
            for(unsigned j=0;j<len;j++)payload[j]=(uint8_t)(j*71+n+tail+(j>>8));
            put(&down,payload,len);
            bad_ack=1;
            assert(m2w_exchange(&dc,payload,len,rx,sizeof rx)==(int)len);
            assert(!memcmp(rx,payload,len) && !used(&down) && used(&up)==len);
            take(&up,check,len);assert(!memcmp(payload,check,len));
            drop_once=1;
            assert(m2w_transaction(&dc,5,len,payload,rx,sizeof rx)==(int)len);
            assert(!memcmp(rx,payload,len) && !used(&up) && !used(&down));
        }
    }
    assert(m2w_set_transfer_size(&dc,1016)<0 && m2w_set_transfer_size(&dc,130)<0);
    assert(m2w_exchange(&dc,payload,1013,rx,sizeof rx)<0);
    assert(m2w_exchange(&dc,NULL,0,rx,1011)<0);
    assert(m2w_set_transfer_size(&dc,128)==128);
    uint8_t oversized[144]={35,192,224,128,0,53,dc.seq>>8,dc.seq,2,0,129,10};
    assert(!exchange_frame(oversized,sizeof oversized,clock_us));
    oversized[0]=2;oversized[8]=4;oversized[10]=129;
    assert(!exchange_frame(oversized,12,clock_us));
    assert(!used(&up) && bulk_active==128);
    unsigned before=clock_us;
    drop_once=1;
    assert(m2w_transaction(&dc,5,0,NULL,rx,sizeof rx)==4);
    uint32_t stamp;memcpy(&stamp,rx,4);
    assert(__builtin_bswap32(stamp)==before+16667);
    for(unsigned i=0;i<65536;i++)assert(!m2w_exchange(&dc,NULL,0,rx,sizeof rx));
    assert(!m2w_close(&dc));
    assert(m2w_exchange(&dc,NULL,0,rx,sizeof rx)<0);
}
static void policies(void){
    uint8_t start[16]={[11]=2},info[24];
    assert(m2w_begin(&dc,bus,NULL,58,11,M2W_TRANSFER_MAX)<0);
    link_bulk=(bulk_config){0};
    dev_publish(2,clock_us);dev_reply(start,info,clock_us);
    assert(m2w_begin(&dc,bus,NULL,59,11,M2W_TRANSFER_MAX)==1012);
    assert(!m2w_close(&dc));
    assert(bulk_parse(&link_bulk,"256","768","1"));
    dev_publish(2,clock_us);dev_reply(start,info,clock_us);
    assert(m2w_begin(&dc,bus,NULL,60,11,M2W_TRANSFER_MAX)==768);
    assert(!m2w_close(&dc));
    assert(m2w_open(&dc,bus,NULL,61,768)==768);
    put(&down,payload,sizeof payload);
    assert(m2w_exchange(&dc,NULL,0,rx,sizeof rx)==768);
    assert(m2w_set_transfer_size(&dc,128)==128 && used(&down)==244);
    assert(m2w_exchange(&dc,NULL,0,rx,sizeof rx)==128);
    assert(m2w_set_transfer_size(&dc,0)==512);
    assert(m2w_exchange(&dc,NULL,0,rx,sizeof rx)==116 && !memcmp(rx,payload+896,116));
    assert(!m2w_close(&dc));
    link_bulk.locked=1;
    assert(m2w_open(&dc,bus,NULL,62,128)==128);
    assert(m2w_set_transfer_size(&dc,1012)==1012);
    assert(!m2w_close(&dc));
    dev_publish(2,clock_us);dev_reply(start,info,clock_us);
    assert(m2w_begin(&dc,bus,NULL,64,11,M2W_TRANSFER_MAX)==256 && dev_token==desired);
    assert(m2w_transaction(&dc,5,32,payload,rx,sizeof rx)<0);
    put(&down,payload,400);
    assert(!m2w_exchange(&dc,payload,12,rx,sizeof rx) && used(&down)==400);
    take(&up,check,12);
    assert(m2w_exchange(&dc,NULL,0,rx,sizeof rx)==256);
    assert(!m2w_close(&dc));
    // Old v4 never inherits a negotiated size, regardless of the saved policy.
    uint32_t q[]={65u<<16,0x01000004};
    assert(!bus(NULL,q,2));assert(bus(NULL,q,2));
    put(&down,payload,1012);
    q[0]++;q[1]=0x02000004;
    assert(bus(NULL,q,2) && cached==524 && used(&down)==500);
    link_bulk=(bulk_config){0};
    assert(m2w_open(&dc,bus,NULL,66,1012)==1012);
    offline=1;
    assert(m2w_set_transfer_size(&dc,768)<0 && !dc.bytes);
    offline=0;
}
static void packet_counts(void){
    const unsigned sizes[]={128,256,512,768,1012};
    assert(m2w_open(&dc,bus,NULL,67,0)==512);
    for(unsigned i=0;i<5;i++){
        unsigned n=sizes[i];
        assert(m2w_set_transfer_size(&dc,n)==(int)n);
        unsigned bytes=0,polls=0;
        for(unsigned b=0;b<8;b++){put(&down,payload,1012);put(&down,payload,484);}
        while(used(&down)){
            int got=m2w_exchange(&dc,NULL,0,rx,sizeof rx);
            assert(got>0 && (unsigned)got<=n);
            bytes+=got;polls++;
        }
        assert(bytes==8*1496 && polls==(bytes+n-1)/n);
        printf("%4u bytes: %u Maple polls for eight 1496-byte records\n",n,polls);
    }
    assert(!m2w_close(&dc));
}
int main(void){
    config();sweep();policies();packet_counts();
    puts("222 sizes, full duplex, tails, cached retries, wrap, policy and legacy isolation passed");
    return 0;
}
