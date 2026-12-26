// Translate AFO's original server only. TCP state and retransmission
// remain with the Dreamcast and the server. No TCP listener on the Pico.
#pragma once
#include "lwip/prot/tcp.h"

#define AFO_FLOWS 8
#define AFO_TIMEOUT_MS 300000u
static ip_addr_t afo_server;
// Snapshot of https://dreamcast.online/afo.txt. Keep the stock destination
// in the game so the same disc still works with DreamPi's own redirect.
static const volatile struct {
    char tag[16];
    uint8_t ip[4];
} afo_config={"MAPLE-AFO-IP-01",{146,185,135,179}};
static void afo_init(void){
    IP4_ADDR(&afo_server,afo_config.ip[0],afo_config.ip[1],afo_config.ip[2],afo_config.ip[3]);
}
typedef struct {
    uint16_t console_port,server_port,wan_port;
    uint32_t last;
} afo_flow;
static afo_flow flows[AFO_FLOWS];
static bool afo_replied;
static uint16_t next_port=40960; // below lwIP's dynamic TCP range

static void afo_reset(void){
    afo_active=afo_replied=false;
    memset(flows,0,sizeof(flows));
}

static afo_flow *afo_lookup(bool outgoing,uint16_t src,uint16_t dst,uint8_t flags){
    uint32_t now=sys_now();
    afo_flow *oldest=flows;
    for(unsigned i=0;i<AFO_FLOWS;i++){
        afo_flow *f=flows+i;
        if(f->wan_port && now-f->last>AFO_TIMEOUT_MS)f->wan_port=0;
        if(f->wan_port && (outgoing?
           (f->console_port==src && f->server_port==dst):
           (f->wan_port==dst && f->server_port==src))){
            f->last=now;
            return f;
        }
        if(!f->wan_port || (oldest->wan_port && now-f->last>now-oldest->last))oldest=f;
    }
    if(!outgoing || (flags&(TCP_SYN|TCP_ACK|TCP_RST|TCP_FIN))!=TCP_SYN)return NULL;
    // Allocate a distinct LAN port for each client connection, including
    // after a redial. Do not recycle a still-active port at counter wrap.
    for(;;){
        uint16_t port=next_port++;
        if(next_port==49152)next_port=40960;
        unsigned i=0;
        while(i<AFO_FLOWS && flows[i].wan_port!=port)i++;
        if(i==AFO_FLOWS){
            *oldest=(afo_flow){src,dst,port,now};
            return oldest;
        }
    }
}

static int afo_tcp(struct pbuf *p,struct netif *input){
    struct netif *wifi=netif_default;
    bool out=input==&serial_net;
    ip_addr_t old,src,dst;
    IP4_ADDR(&old,63,251,242,131);
    uint8_t h[60];
    struct pbuf *b=NULL;
    if(!wifi || wifi==&serial_net || (!out && input!=wifi))return 0;
    unsigned got=pbuf_copy_partial(p,h,sizeof(h),0);
    if(got<20)return 0;
    memcpy(&src,h+12,4);memcpy(&dst,h+16,4);
    if(out){
        if(!ip_addr_cmp(&src,&console) || !ip_addr_cmp(&dst,&old))goto done;
    }else if(!afo_active || !ip_addr_cmp(&src,&afo_server) ||
             !ip_addr_cmp(&dst,netif_ip4_addr(wifi)))return 0;

    unsigned ihl=4u*(h[0]&15),total=256u*h[2]+h[3];
    if((h[0]>>4)!=4 || ihl<20 || got<ihl || total<ihl+20 || total>1500 ||
       total>p->tot_len || (h[6]&0xbf) || h[7] || inet_chksum(h,ihl))goto done;
    unsigned n=total-ihl;
    b=pbuf_alloc(PBUF_IP,n,PBUF_RAM);
    if(!b || pbuf_copy_partial(p,b->payload,n,ihl)!=n)goto done;
    struct tcp_hdr *tcp=b->payload;
    if(TCPH_HDRLEN_BYTES(tcp)<20 || TCPH_HDRLEN_BYTES(tcp)>n ||
       !tcp->src || !tcp->dest || inet_chksum_pseudo(b,IP_PROTO_TCP,n,&src,&dst))goto done;
    afo_flow *f=afo_lookup(out,lwip_ntohs(tcp->src),lwip_ntohs(tcp->dest),TCPH_FLAGS(tcp));
    if(!f)goto done;
    if(out){
        // Bind before the first gameplay packet, even if the other peer
        // sends first. Scope unsolicited UDP to this PPP session only.
        if(!afo_active)afo_active=port_for(AFO_PORT,sys_now())!=NULL;
        src=*netif_ip4_addr(wifi);
        dst=afo_server;
        tcp->src=lwip_htons(f->wan_port);
    }else{
        if(used(&down)+2*(total+16)>CAP)goto done;
        if(!(TCPH_FLAGS(tcp)&TCP_RST))afo_replied=true;
        src=old;
        dst=console;
        tcp->dest=lwip_htons(f->console_port);
    }
    tcp->chksum=0;
    tcp->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,n,&src,&dst);
    ip4_output_if_src(b,&src,&dst,64,h[1],IP_PROTO_TCP,out?wifi:&serial_net);
done:
    if(b)pbuf_free(b);
    pbuf_free(p);
    return 1;
}
