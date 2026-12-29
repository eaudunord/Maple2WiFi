// Single native USB host port, polled on core 0. No control transfers on core 1.
// Register references: Linux asix_devices.c and ASIX ax88179a_772d.c.
#pragma once
#include "asix_frames.h"
#ifndef AX_TEST
#include "tusb.h"
#include "host/usbh_pvt.h"
#include "lwip/etharp.h"
#include "lwip/sys.h"
#include "netif/ethernet.h"
#endif

static bool wired;
static struct netif ax_net;
enum { AX_QUEUE=8 };
static struct {
    uint16_t vid,pid,rev;
    uint8_t dev,in,out,chip,mac[6],buf[20];
    bool modern,busy,failed,link,rx,tx,removed;
    unsigned step,partner,mode,queued,head;
    unsigned sent,received,bad;
    uint32_t due,start;
    ax_partial partial;
    uint8_t input[8192] __attribute__((aligned(4)));
    uint8_t output[AX_QUEUE][AX_TX_MAX] __attribute__((aligned(4)));
    uint16_t size[AX_QUEUE];
} ax;

static void ax_receive(const uint8_t *data,unsigned len){
    ax.received++;
    struct pbuf *p=pbuf_alloc(PBUF_RAW,len,PBUF_POOL);
    if(!p)return;
    if(pbuf_take(p,data,len)!=ERR_OK || ax_net.input(p,&ax_net)!=ERR_OK)pbuf_free(p);
}
// Core 0 owns the queue. Submit immediately, leaving a refused transfer
// at the head for ax_tick. Only ax_done releases an in-flight buffer.
static void ax_kick_tx(void){
    if(!ax.tx && ax.queued && wired && ax.dev && ax.link && !ax.failed &&
       !ax.removed && tuh_mounted(ax.dev))
        ax.tx=usbh_edpt_xfer(ax.dev,ax.out,ax.output[ax.head],ax.size[ax.head]);
}
static err_t ax_send(struct netif *n,struct pbuf *p){
    (void)n;
    if(!ax.link || ax.failed || ax.removed)return ERR_IF;
    if(ax.queued==AX_QUEUE)return ERR_MEM;
    if(p->tot_len>AX_FRAME_MAX || p->tot_len<14)return ERR_BUF;
    unsigned slot=(ax.head+ax.queued)%AX_QUEUE;
    uint8_t *b=ax.output[slot];
    if(pbuf_copy_partial(p,b+(ax.modern?8:4),p->tot_len,0)!=p->tot_len)return ERR_BUF;
    ax.size[slot]=ax_wrap(b,p->tot_len,ax.modern);
    ax.queued++;
    ax_kick_tx();
    return ERR_OK;
}
static err_t ax_init_net(struct netif *n){
    n->name[0]='e';n->name[1]='n';
    n->mtu=1500;n->hwaddr_len=6;
    memcpy(n->hwaddr,ax.mac,6);
    n->flags=NETIF_FLAG_ETHARP|NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHERNET;
    n->output=etharp_output;n->linkoutput=ax_send;
    netif_set_hostname(n,"maple2wifi");
    return ERR_OK;
}

static bool ax_open(uint8_t port,uint8_t dev,const tusb_desc_interface_t *itf,uint16_t len){
    (void)port;
    if(ax.dev || ax.removed || len<sizeof *itf || itf->bLength!=sizeof *itf)return false;
    if(!tuh_vid_pid_get(dev,&ax.vid,&ax.pid) || ax.vid!=0x0b95 ||
       itf->bInterfaceClass!=0xff || itf->bAlternateSetting)return false;
    ax.modern=ax.pid==0x1790;
    if(!ax.modern && ax.pid!=0x7720 && ax.pid!=0x772a && ax.pid!=0x772b)return false;
    const uint8_t *p=(const uint8_t *)itf;
    const tusb_desc_endpoint_t *in=NULL,*out=NULL;
    for(unsigned i=sizeof *itf;i+2<=len;i+=p[i]){
        if(p[i]<2 || p[i]>len-i)return false;
        if(p[i+1]==TUSB_DESC_INTERFACE)break;
        if(p[i+1]!=TUSB_DESC_ENDPOINT || p[i]!=sizeof(tusb_desc_endpoint_t))continue;
        const tusb_desc_endpoint_t *ep=(const void *)(p+i);
        if(ep->bmAttributes.xfer!=TUSB_XFER_BULK)continue;
        if(ep->wMaxPacketSize!=64 || !(ep->bEndpointAddress&15) || (ep->bEndpointAddress&0x70))return false;
        if(ep->bEndpointAddress&128)in=ep;else out=ep;
    }
    if(!in || !out || !tuh_edpt_open(dev,in) || !tuh_edpt_open(dev,out))return false;
    ax.in=in->bEndpointAddress;ax.out=out->bEndpointAddress;ax.dev=dev;
    return true;
}
static bool ax_config(uint8_t dev,uint8_t itf){
    usbh_driver_set_config_complete(dev,itf);
    return true;
}
static void ax_close(uint8_t dev){
    if(dev && dev==ax.dev){ax.removed=true;ax.link=false;}
}
static bool ax_done(uint8_t dev,uint8_t ep,xfer_result_t result,uint32_t len){
    if(dev!=ax.dev || ax.removed)return false;
    if(result!=XFER_RESULT_SUCCESS)ax.failed=true;
    if(ep==ax.in){
        ax.rx=false;
        if(!ax.failed && ax.link && len && len<=sizeof ax.input){
            bool valid=ax.modern?ax_modern_rx(ax.input,len,ax_receive):
                                 ax_legacy_rx(&ax.partial,ax.input,len,ax_receive);
            if(!valid)ax.bad++;
        }
    }else if(ep==ax.out && ax.tx){
        if(!ax.failed)ax.sent++;
        ax.tx=false;ax.head=(ax.head+1)%AX_QUEUE;ax.queued--;
        ax_kick_tx();
    }
    return true;
}
static bool ax_ok(void){return true;}
usbh_class_driver_t const *usbh_app_driver_get_cb(uint8_t *count){
    static const usbh_class_driver_t driver={
        .name="ASIX",.init=ax_ok,.deinit=ax_ok,.open=ax_open,.set_config=ax_config,
        .xfer_cb=ax_done,.close=ax_close
    };
    *count=1;return &driver;
}

// Control sequencer. Delay starts after completion. No persistent device writes.
enum { ID, STATUS, PHY, MAC, EEPROM0, EEPROM1, EEPROM2, RESET,
       POLL=64, BMSR, PARTNER, RELEASE, CHECK, ENABLE, ONLINE=100 };
static unsigned ax_next,ax_wait,ax_expected;
static void ax_control_done(tuh_xfer_t *x){
    ax.busy=false;
    // A no-data request may report the SETUP packet length in TinyUSB.
    if(ax.removed || x->result!=XFER_RESULT_SUCCESS || (ax_expected && x->actual_len!=ax_expected)){
        ax.failed=true;return;
    }
    switch(ax.step){
    case RESET+1:if(ax.modern)memcpy(ax.mac,ax.buf,6);break;
    case ID:
        ax.rev=ax_u16(ax.buf+12);
        if(ax.modern && ax.rev!=0x0300)ax.failed=true;
        break;
    case STATUS:
        ax.chip=ax.buf[0]&0x70;
        if(ax.chip>0x20)ax.failed=true;
        break;
    case PHY:
        if((ax.buf[1]&31)!=16)ax.failed=true;
        break;
    case MAC:memcpy(ax.mac,ax.buf,6);break;
    case EEPROM0:case EEPROM1:case EEPROM2:
        memcpy(ax.mac+2*(ax.step-EEPROM0),ax.buf,2);break;
    case BMSR:
        if(!(ax.buf[0]&4)){ax.partner=0;ax_next=RELEASE;}
        break;
    case PARTNER:ax.partner=ax_u16(ax.buf)&0x1e0;break;
    }
    ax.step=ax_next;ax.due=sys_now()+ax_wait;
}
static void ax_request(unsigned cmd,unsigned val,unsigned idx,int size,uint64_t data,
                       unsigned delay,unsigned next){
    static tusb_control_request_t setup;
    ax_next=next;ax_wait=delay;
    ax.start=sys_now();ax.busy=true;
    ax_expected=size<0?-size:size;
    if(ax.step==ID){
        if(!tuh_descriptor_get_device(ax.dev,ax.buf,18,ax_control_done,0))ax.failed=true;
        return;
    }
    if(size==6)memcpy(ax.buf,ax.mac,6);
    else if(size>0){
        ax_write32(ax.buf,data);
        if(size==5)ax.buf[4]=data>>32;
    }
    setup=(tusb_control_request_t){.bmRequestType=size<0?0xc0:0x40,.bRequest=cmd,
        .wValue=val,.wIndex=idx,.wLength=ax_expected};
    tuh_xfer_t x={.daddr=ax.dev,.setup=&setup,.buffer=ax.buf,.complete_cb=ax_control_done};
    if(!tuh_control_xfer(&x))ax.failed=true;
}
typedef struct {uint8_t cmd;uint16_t val,idx;int8_t size;uint64_t data;unsigned delay;} ax_op;
#define AX_REG(reg,n,v) {1,reg,n,n,v,0}
static void ax_sequence(const ax_op *ops,unsigned base){
    ax_op op=ops[ax.step-base];
    if(!op.cmd){
        ax.step=base==RESET?POLL:ONLINE;
        return;
    }
    ax_request(op.cmd,op.val,op.idx,op.size,op.data,op.delay,ax.step+1);
}
static void ax_tick(void){
    if(!ax.dev || ax.failed || ax.removed || !tuh_mounted(ax.dev))return;
    if(wired && ax.link){
        if(!ax.rx)ax.rx=usbh_edpt_xfer(ax.dev,ax.in,ax.input,sizeof ax.input);
        ax_kick_tx();
    }
    uint32_t now=sys_now();
    if(ax.busy){if(now-ax.start>1500)ax.failed=true;return;}
    if((int32_t)(now-ax.due)<0)return;
    bool d=ax.modern;
    unsigned phy=d?3:16;
    switch(ax.step){
    case ID:ax_request(0,0,0,-18,0,0,d?RESET:STATUS);break;
    case STATUS:ax_request(9,0,0,-1,0,0,PHY);break;
    case PHY:ax_request(0x19,0,0,-2,0,0,ax.chip==0x20?EEPROM0:MAC);break;
    case EEPROM0:case EEPROM1:case EEPROM2:
        ax_request(11,4+ax.step-EEPROM0,0,-2,0,0,ax.step+1);break;
    case MAC:ax_request(0x13,0,0,-6,0,0,RESET);break;
    case POLL:
        if((ax.mac[0]&1) || !memcmp(ax.mac,"\0\0\0\0\0",6)){ax.failed=true;break;}
        if(d)ax.step=BMSR;else ax_request(6,0,0,0,0,0,BMSR);
        break;
    case BMSR:case PARTNER:
        ax_request(d?2:7,phy,ax.step==BMSR?1:5,-2,0,0,ax.step+1);break;
    case RELEASE:
        if(d)ax.step=CHECK;else ax_request(10,0,0,0,0,0,CHECK);
        break;
    case CHECK:{
        unsigned mode=ax.partner&256?256:ax.partner&128?128:ax.partner&64?64:ax.partner&32;
        if(mode!=ax.mode){
            ax.link=false;ax.mode=mode;ax.partial.have=ax.partial.need=0;
            ax.queued=ax.tx?1:0;
            if(mode){ax.step=ENABLE;break;}
        }
        ax.step=POLL;ax.due=now+500;break;
    }
    case ONLINE:ax.link=true;ax.step=POLL;ax.due=now+500;break;
    default:
        if(ax.step>=ENABLE){
            bool fast=ax.mode>=128,full=ax.mode==256 || ax.mode==64;
            if(!d)ax_request(0x1b,0x134|(fast?512:0)|(full?2:0),0,0,0,0,ONLINE);
            else{
                const ax_op enable[]={
                    AX_REG(11,2,0),AX_REG(0xb7,1,0),AX_REG(0xb5,1,0xa5),AX_REG(0x54,2,0x410),
                    AX_REG(0xb8,1,0x29),AX_REG(0x6d,3,fast?0x7078:0xff70fa),
                    AX_REG(0xc0,1,fast?0x40:0xfa),AX_REG(14,1,0),AX_REG(0x2e,5,0x3f03000007ULL),
                    AX_REG(0x22,2,full?0x132:0x130),AX_REG(11,2,0x1aa),AX_REG(0xb7,1,3),{0}};
                ax_sequence(enable,ENABLE);
            }
        }else if(d){
            static const ax_op init[]={
                {0x31,0,0,1,2,500},{1,16,6,-6},AX_REG(0x34,1,0),AX_REG(0x35,1,0),
                AX_REG(0xb9,1,2),AX_REG(11,2,0),AX_REG(0x2b,1,0),AX_REG(0x41,1,255),
                AX_REG(0x43,1,0),AX_REG(0x46,1,0),AX_REG(0x9e,1,0),AX_REG(0xb1,1,0),
                AX_REG(0xcc,1,1),AX_REG(0xb7,1,0),AX_REG(14,1,0),AX_REG(0xb0,1,0),
                {2,3,4,2,0x05e1},{2,3,0,2,0x1200},{0}};
            ax_sequence(init,RESET);
        }else{
            bool a=ax.chip!=0;
            const ax_op init[]={
                {0x1f,a?128:176,0,0,0,5},{0x22,a?17:1,0,0,0,10},
                {0x20,a?96:64,0,0,0,10},{0x20,a?32:0,0,0,0,160},
                {0x20,0},{0x20,a?32:40,0,0,0,200},
                {0x12,0xc15,0x12},{0x14,0,0,6},{0x10,0x88},{6},
                {8,16,4,2,0x05e1},{8,16,0,2,0x1200},{10},
                {ax.chip==0x20?0x2a:0,0x8000,0x8001},{0}};
            ax_sequence(init,RESET);
        }
    }
}
#undef AX_REG
