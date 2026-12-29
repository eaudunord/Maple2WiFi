// cc -std=c11 -Wall -fsanitize=address,undefined -no-pie tests/test_asix.c -o /tmp/asix && /tmp/asix
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#define AX_TEST
enum {ERR_OK,ERR_IF,ERR_MEM,ERR_BUF,PBUF_RAW,PBUF_POOL,
    NETIF_FLAG_ETHARP=1,NETIF_FLAG_BROADCAST=2,NETIF_FLAG_ETHERNET=4,
    TUSB_DESC_INTERFACE=4,TUSB_DESC_ENDPOINT=5,TUSB_XFER_BULK=2,XFER_RESULT_SUCCESS=0};
typedef int err_t;
typedef unsigned xfer_result_t;
struct pbuf {unsigned tot_len;uint8_t payload[1536];};
struct netif {
    char name[2];uint8_t hwaddr[6];unsigned mtu,hwaddr_len,flags,output;
    int (*linkoutput)(struct netif*,struct pbuf*);
    int (*input)(struct pbuf*,struct netif*);
};
#define netif_set_hostname(n,h) assert(!strcmp(h,"maple2wifi"))
#define etharp_output 1
static struct pbuf packet;
static unsigned received;
static struct pbuf *pbuf_alloc(int type,unsigned n,int pool){
    assert(n<=sizeof packet.payload);packet.tot_len=n;return &packet;
}
static int pbuf_take(struct pbuf *p,const void *src,unsigned n){memcpy(p->payload,src,n);return 0;}
static unsigned pbuf_copy_partial(struct pbuf *p,void *dst,unsigned n,int off){memcpy(dst,p->payload+off,n);return n;}
static void pbuf_free(struct pbuf *p){assert(0);}
static int input(struct pbuf *p,struct netif *n){received++;return 0;}
typedef struct {uint8_t bLength,type,num,bAlternateSetting,count,bInterfaceClass,pad[3];} tusb_desc_interface_t;
typedef struct __attribute__((packed)) {
    uint8_t len,type,bEndpointAddress;struct {uint8_t xfer;} bmAttributes;
    uint16_t wMaxPacketSize;uint8_t interval;
} tusb_desc_endpoint_t;
typedef struct {uint8_t bmRequestType,bRequest;uint16_t wValue,wIndex,wLength;} tusb_control_request_t;
typedef struct transfer {
    unsigned daddr,result,actual_len;
    tusb_control_request_t *setup;uint8_t *buffer;void (*complete_cb)(struct transfer *);
} tuh_xfer_t;
typedef struct {
    char *name;bool (*init)(void),(*deinit)(void);
    bool (*open)(uint8_t,uint8_t,const tusb_desc_interface_t*,uint16_t);
    bool (*set_config)(uint8_t,uint8_t);
    bool (*xfer_cb)(uint8_t,uint8_t,xfer_result_t,uint32_t);void (*close)(uint8_t);
} usbh_class_driver_t;
static unsigned clock_ms,pid,rev,chip,requests;
static bool cable,enabled;
static uint8_t mac[]={2,11,22,33,44,55};
static uint32_t sys_now(void){return clock_ms;}
static bool tuh_vid_pid_get(int dev,uint16_t *v,uint16_t *p){*v=0xb95;*p=pid;return true;}
static bool tuh_mounted(int dev){return true;}
static bool tuh_edpt_open(int dev,const tusb_desc_endpoint_t *ep){return true;}
static void usbh_driver_set_config_complete(int dev,int itf){}
static unsigned submits;
static bool refuse;
static bool usbh_edpt_xfer(int dev,int ep,uint8_t *buf,int n){
    if(!(ep&128)){submits++;if(refuse)return false;}
    return true;
}
static bool tuh_descriptor_get_device(int dev,uint8_t *buf,int n,void (*cb)(tuh_xfer_t*),int u){
    buf[12]=rev;buf[13]=rev>>8;cb(&(tuh_xfer_t){.actual_len=n});return true;
}
static bool tuh_control_xfer(tuh_xfer_t *x){
    requests++;
    tusb_control_request_t r=*x->setup;
    unsigned cmd=r.bRequest,i=r.wIndex,v=r.wValue,n=r.wLength;
    uint8_t *b=x->buffer;
    if(r.bmRequestType==0xc0){
        memset(b,0,n);
        if(cmd==9)b[0]=chip;
        else if(cmd==0x19)b[1]=16;
        else if(cmd==0x13 || (cmd==1 && v==16)){assert(n==6);memcpy(b,mac,6);}
        else if(cmd==11){assert(v>=4 && v<=6);memcpy(b,mac+2*(v-4),2);}
        else{
            assert((cmd==2 && v==3) || (cmd==7 && v==16));
            if(i==1)b[0]=cable?4:0;
            else {assert(i==5);b[1]=1;}
        }
    }else{
        if(cmd==0x1b && v==0x336)enabled=true;
        if(cmd==1 && v==0xb7 && b[0]==3)enabled=true;
        if(cmd==1 && v==0x2e)assert(n==5 && !memcmp(b,"\x07\0\0\x03\x3f",5));
        if(cmd==0x14)assert(!memcmp(b,mac,6));
    }
    x->actual_len=n?n:8;x->complete_cb(x);return true;
}
#include "../firmware/asix.h"
static void advance(unsigned n){while(n--){clock_ms+=5;ax_tick();}}
static void attach(unsigned product,unsigned ver,unsigned generation){
    memset(&ax,0,sizeof ax);
    wired=false;enabled=false;cable=true;requests=0;
    pid=product;rev=ver;chip=generation;
    const uint8_t descriptors[]={9,4,0,0,2,255,0,0,0,7,5,0x82,2,64,0,0,7,5,3,2,64,0,0};
    assert(!ax_open(0,1,(const void *)descriptors,sizeof descriptors-1));
    assert(ax_open(0,1,(const void *)descriptors,sizeof descriptors));
    ax_config(1,0);advance(500);
}
static void run(unsigned product,unsigned ver,unsigned generation){
    attach(product,ver,generation);
    assert(ax.link && enabled && !ax.failed && !memcmp(mac,ax.mac,6));
    wired=true;ax_init_net(&ax_net);ax_net.input=input;received=0;
    struct pbuf frame={.tot_len=60,.payload={0x42}};
    submits=0;
    for(unsigned i=0;i<AX_QUEUE;i++)assert(ax_send(&ax_net,&frame)==ERR_OK);
    assert(ax.tx && submits==1);
    assert(ax_send(&ax_net,&frame)==ERR_MEM);
    advance(1);assert(ax.rx && ax.tx);
    unsigned len=ax.size[0];uint8_t *b=ax.output[0];
    if(ax.modern){
        assert(len==72 && ax_u32(b)==(60u|(60u<<21)) && b[8]==0x42);
        ax.input[0]=0x42;
        ax_write32(ax.input+64,0x003c0800);
        ax_write32(ax.input+72,(64<<13)|1);
        ax_done(1,ax.in,0,80);
        assert(!ax_modern_rx(ax.input,72,ax_receive));
        ax_write32(ax.input+64,0x803c0800);
        ax_modern_rx(ax.input,80,ax_receive);
    }else{
        assert(len==68 && ax_u32(b)==0xffc3003c && ax_u32(b+64)==0xffff0000);
        memcpy(ax.input,b,3);ax_done(1,ax.in,0,3);advance(1);
        memcpy(ax.input,b+3,len-3);ax_done(1,ax.in,0,len-3);
        assert(!ax_legacy_rx(&ax.partial,(const uint8_t *)"xxxx",4,ax_receive));
    }
    assert(received==1 && packet.payload[0]==0x42 && packet.tot_len==60);
    ax_done(1,ax.out,0,len);assert(ax.queued==AX_QUEUE-1);
    assert(ax.tx && submits==2 && ax.head==1);
    refuse=true;
    ax_done(1,ax.out,0,len);
    assert(!ax.tx && submits==3 && ax.queued==AX_QUEUE-2 && ax.head==2);
    refuse=false;
    ax_tick();
    assert(ax.tx && submits==4 && ax.queued==AX_QUEUE-2 && ax.head==2);
    cable=false;advance(200);assert(!ax.link && ax_send(&ax_net,&frame)==ERR_IF);
    cable=true;advance(200);assert(ax.link);
    ax_close(1);assert(!ax.link && ax.removed);
}
int main(void){
    attach(0x1790,0x0200,0);assert(ax.failed && !requests);
    attach(0x772a,1,0x30);assert(ax.failed && requests==1);
    run(0x7720,1,0);run(0x772a,1,16);run(0x772b,1,32);run(0x1790,0x300,0);
    uint8_t buffer[AX_TX_MAX]={0};
    assert(ax_wrap(buffer,1514,true)==1528);
    assert(ax_u32(buffer)==(1514u|(111u<<21)));
    assert(ax_wrap(buffer,1519,false)==0);
    assert(ax_wrap(buffer,1519,true)==0);
    ax_partial part={0};
    unsigned size=ax_wrap(buffer,1514,false);
    received=0;
    for(unsigned i=0;i<size;i+=64)
        assert(ax_legacy_rx(&part,buffer+i,size-i>64?64:size-i,ax_receive));
    assert(received==1 && packet.tot_len==1514);
    ax_write32(buffer+128,0x003c0800);
    ax_write32(buffer+136,0x003c0800);
    ax_write32(buffer+144,(128<<13)|2);
    assert(ax_modern_rx(buffer,152,ax_receive) && received==3);
    puts("ASIX simulated enumeration, revision guards, link, framing, queues and teardown passed");
}
