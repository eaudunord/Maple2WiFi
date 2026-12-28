// IPv4 TCP source NAT. The console and remote peer own TCP, including
// retransmission, sequence numbers, options, receive windows and congestion.
#pragma once
#include "lwip/prot/tcp.h"
#define NAT_TCP_MAX 64
#define NAT_FIRST 40960
#define NAT_END 49152
#if defined(TCP_LOCAL_PORT_RANGE_START) && TCP_LOCAL_PORT_RANGE_START < NAT_END
#error "Reserve separate lwIP and translation ports"
#endif
typedef struct {
    ip_addr_t original,remote;
    uint16_t console_port,server_port,wan_port;
    uint32_t last,isn;
    uint8_t fin;
    bool established;
} nat_flow;
static nat_flow flows[NAT_TCP_MAX];
static uint16_t next_port=NAT_FIRST;

static uint16_t nat_port(void){
    for(;;){
        uint16_t port=next_port++;
        if(next_port==NAT_END)next_port=NAT_FIRST;
        unsigned i=0;
        while(i<NAT_TCP_MAX && flows[i].wan_port!=port)i++;
        if(i==NAT_TCP_MAX)return port;
    }
}
static nat_flow *nat_lookup(bool out,const ip_addr_t *peer_ip,uint16_t sport,uint16_t dport,
                            unsigned flags,uint32_t isn,const char **reason){
    uint32_t now=sys_now();
    bool syn=out && (flags&(TCP_SYN|TCP_ACK|TCP_RST|TCP_FIN))==TCP_SYN;
    nat_flow *empty=NULL,*closed=NULL;
    for(unsigned i=0;i<NAT_TCP_MAX;i++){
        nat_flow *f=flows+i;
        // Preserve half-closed sessions. Reclaim fully closed entries first.
        unsigned timeout=f->fin==3?30000u:(f->established?7440000u:240000u);
        if(f->wan_port && now-f->last>=timeout)f->wan_port=0;
        if(!f->wan_port){if(!empty)empty=f;continue;}
        if(f->fin==3 && (!closed || now-f->last>now-closed->last))closed=f;
        if(out){
            if(f->console_port!=sport || f->server_port!=dport ||
               !ip_addr_cmp(&f->original,peer_ip))continue;
            if(syn && (f->isn!=isn || f->fin==3)){empty=f;break;}
        }else if(f->wan_port!=dport || f->server_port!=sport ||
                 !ip_addr_cmp(&f->remote,peer_ip))continue;
        f->last=now;
        return f;
    }
    if(!syn){*reason="TCP_NO_FLOW";return NULL;}
    if(!empty)empty=closed;
    if(!empty){*reason="TCP_TABLE_FULL";return NULL;}
    uint16_t port=nat_port();
    *empty=(nat_flow){.original=*peer_ip,.remote=afo_lobby(peer_ip,dport)?afo_server:*peer_ip,
                     .console_port=sport,.server_port=dport,.wan_port=port,.isn=isn,.last=now};
#ifdef M2W_VPN
    if(peer && vpn.ready && dport==vpn_rules.r[0].port && peer_ip->addr==lwip_htonl(vpn_rules.r[0].from))
        empty->remote.addr=lwip_htonl(vpn_rules.r[0].to);
#endif
    return empty;
}

static int nat_tcp(struct pbuf *p,struct netif *input){
    struct netif *wifi=netif_default;
    bool out=input==&serial_net;
    if(!out && input!=wifi)return 0;
    uint8_t h[64]={0};
    struct pbuf *b=NULL;
    unsigned got=pbuf_copy_partial(p,h,sizeof(h),0);
    unsigned ihl=4u*(h[0]&15),total=256u*h[2]+h[3];
    ip_addr_t src,dst;
    memcpy(&src,h+12,4);memcpy(&dst,h+16,4);
    ip_addr_t endpoint=out?dst:src;
    unsigned sport=0,dport=0;
    if(ihl>=20 && got>=ihl+4){
        sport=h[ihl]*256u+h[ihl+1];dport=h[ihl+2]*256u+h[ihl+3];
    }
    // Let lwIP handle its own connections (e.g. the UPnP HTTP client).
    if(!out && (!wifi || !ip_addr_cmp(&dst,netif_ip4_addr(wifi)) ||
                dport<NAT_FIRST || dport>=NAT_END))return 0;
    const char *reason="TCP_INVALID";
    int detail=-1;
    if(!wifi || wifi==&serial_net){reason="TCP_NO_WIFI";goto done;}
    if((h[0]>>4)!=4 || ihl<20 || got<ihl+4){reason="TCP_IP_HEADER";detail=ihl;goto done;}
    if(total<ihl+20 || total>1500 || total>p->tot_len || (out && total!=p->tot_len)){
        reason="TCP_IP_LENGTH";detail=p->tot_len;goto done;
    }
    if((h[6]&0xbf) || h[7]){reason="TCP_FRAGMENT";detail=256u*h[6]+h[7];goto done;}
    if(inet_chksum(h,ihl)){reason="TCP_IP_CHECKSUM";goto done;}
    if(!sport || !dport){reason="TCP_ZERO_PORT";goto done;}
    if(out && (!ip_addr_cmp(&src,&console) || !direct_unicast(&dst))){
        reason="TCP_BAD_ADDRESS";goto done;
    }
    unsigned n=total-ihl;
    b=pbuf_alloc(PBUF_IP,n,PBUF_RAM);
    if(!b){reason="TCP_NO_MEMORY";goto done;}
    if(pbuf_copy_partial(p,b->payload,n,ihl)!=n)goto done;
    struct tcp_hdr *tcp=b->payload;
    if(TCPH_HDRLEN_BYTES(tcp)<20 || TCPH_HDRLEN_BYTES(tcp)>n){
        reason="TCP_HEADER_LENGTH";detail=TCPH_HDRLEN_BYTES(tcp);goto done;
    }
    if(inet_chksum_pseudo(b,IP_PROTO_TCP,n,&src,&dst)){
        reason="TCP_CHECKSUM";detail=lwip_ntohs(tcp->chksum);goto done;
    }
    unsigned flags=TCPH_FLAGS(tcp),payload=n-TCPH_HDRLEN_BYTES(tcp);
    nat_flow *f=nat_lookup(out,&endpoint,sport,dport,flags,tcp->seqno,&reason);
    if(!f)goto done;
    bool lobby=afo_lobby(&f->original,f->server_port);
    if(out){
        if(lobby && !afo_active && (flags&TCP_SYN)){
            afo_active=port_for(AFO_PORT,sys_now())!=NULL;
            if(!afo_active)dbg_event("AFO_BIND_FAIL",&dst,AFO_PORT,AFO_PORT,0,0,-1);
        }
        src=*netif_ip4_addr(wifi);
        dst=f->remote;
        tcp->src=lwip_htons(f->wan_port);
    }else{
        src=f->original;
        dst=console;
        tcp->dest=lwip_htons(f->console_port);
    }
    tcp->chksum=0;
    tcp->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,n,&src,&dst);
    err_t rc=out?ip4_output_if_src(b,&src,&dst,64,h[1],IP_PROTO_TCP,wifi):
                 send_console(b,&src,h[1],IP_PROTO_TCP);
    if(payload || (flags&(TCP_SYN|TCP_FIN|TCP_RST)) || rc!=ERR_OK){
        const char *kind=out?"TCP_TX":"TCP_RX";
        if(flags&TCP_RST)kind=out?"TCP_RST_TX":"TCP_RST_RX";
        else if(flags&TCP_SYN)kind=out?"TCP_SYN_TX":"TCP_SYN_RX";
        else if(flags&TCP_FIN)kind=out?"TCP_FIN_TX":"TCP_FIN_RX";
        if(!out && flow_count && rc==ERR_OK)kind="TCP_QUEUED";
        dbg_event(kind,&f->remote,f->server_port,f->console_port,f->wan_port,payload,rc);
    }
    if(rc==ERR_OK){
        reason=NULL;
        if(!out && lobby && !(flags&TCP_RST))afo_replied=true;
        if(flags&TCP_ACK)f->established=true;
        if(flags&TCP_FIN)f->fin|=out?1:2;
        if(flags&TCP_RST)f->wan_port=0;
    }else reason="TCP_OUTPUT_FAIL";
done:
    if(reason){
        dbg.tcpdrop++;
        dbg_event(reason,&endpoint,out?dport:sport,out?sport:0,out?0:dport,total,detail);
    }
    if(b)pbuf_free(b);
    pbuf_free(p);
    return 1;
}
