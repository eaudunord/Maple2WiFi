// All VPN state belongs to the lwIP polling core.
#pragma once
#include "lwip/dns.h"
#include "ovpn.h"
#include "ipfilter_model.h"
#ifndef VPN_TEST
static unsigned profile_count;
#ifdef M2W_PROFILE_HEADER
#include M2W_PROFILE_HEADER
static bool use_operator_profiles;
_Static_assert(LWIP_ARRAYSIZE(vpn_profiles)>0,"No operator profiles");
#endif
static int sd_parse_vpn(unsigned index,ovpn_conf_t *conf);
#else
#include "vpn_profiles.h"
static unsigned profile_count=LWIP_ARRAYSIZE(vpn_profiles);
#endif
#ifndef VPN_TEST
#include "pico/rand.h"
#endif

static struct {
    ovpn_conf_t config;
    ovpn_t *client;
    struct udp_pcb *udp;
    struct pbuf *queue[6];
    unsigned first,count,index,tx,rx,drops;
    uintptr_t generation;
    ip_addr_t endpoint,assigned;
    uint32_t started,retry,tick,report;
    bool busy,resolving,ready,waiting;
    ipf_t filter;
    char display[16];
} vpn;

static unsigned vpn_game_session;
// Display only. A game can change lobbies without hanging up PPP. Follow
// successful sends on the actual route, including compatibility redirects.
static void panel_game_send(bool via_vpn,unsigned proto,const uint8_t *seg,unsigned len){
    if(proto!=IP_PROTO_TCP && proto!=IP_PROTO_UDP)return;
    unsigned port=seg[2]*256u+seg[3];
    if(port==53 || (proto==IP_PROTO_UDP && (port==67 || port==123)))return;
    if(proto==IP_PROTO_TCP){
        unsigned header=(seg[12]>>4)*4u,flags=seg[13];
        // Late ACKs and teardown from the previous lobby must not flip it back.
        if(header<20 || header>len || (flags&(TCP_FIN|TCP_RST)) ||
           (!(flags&TCP_SYN) && len==header))return;
    }
    vpn_game_session=via_vpn?active:0;
}
static bool vpn_route(const ovpn_info_t *info,uint32_t address){
    if(info->mask && !((address^info->ip)&info->mask))return true;
    for(int i=0;i<info->nroute;i++){
        uint32_t mask=info->route[i].mask;
        if(mask && !((address^info->route[i].net)&mask))return true;
    }
    return false;
}

static unsigned vpn_header(const uint8_t *ip,size_t n){
    if(n<20 || n>1500 || (ip[0]>>4)!=4 || ip[2]*256u+ip[3]!=n)return 0;
    unsigned h=(ip[0]&15)*4;
    if(h<20 || h>n || (ip[6]&0xbf) || ip[7] || inet_chksum(ip,h))return 0;
    unsigned min=ip[9]==IP_PROTO_TCP?20:ip[9]==IP_PROTO_UDP?8:ip[9]==IP_PROTO_ICMP?8:1501;
    return n-h>=min?h:0;
}

static void vpn_receive_ip(void *ctx,const uint8_t *data,size_t n){
    if(!vpn.ready || !peer || !network_up)return;
    unsigned h=vpn_header(data,n);
    if(!h || memcmp(data+16,&console,4) ||
       !vpn_route(ovpn_info(vpn.client),ipf__get32(data+12))){vpn.drops++;return;}
    uint8_t ip[1500];
    memcpy(ip,data,n);
    if(ip[9]==6 || ip[9]==17){
        uint8_t *seg=ip+h;
        unsigned sport=seg[0]*256u+seg[1],dport=seg[2]*256u+seg[3];
        uint32_t src;
        memcpy(&src,ip+12,4);
        uint32_t original=compat_tuple(false,src,dport,sport,ip[9],0);
        if(original!=src){
            memcpy(ip+12,&original,4);
            ipf__fix_sums(ip,h,seg,n-h,ip[9]==6?16:6);
        }
    }
    ip_addr_t source;
    memcpy(&source,ip+12,4);
    struct pbuf *p=pbuf_alloc(PBUF_IP,n-h,PBUF_RAM);
#ifdef M2W_TIMING
    udp_arrived=TIMING_US;
#endif
    if(p && pbuf_take(p,ip+h,n-h)==ERR_OK &&
       send_console(p,&source,ip[1],ip[9])==ERR_OK)vpn.rx++;
    else vpn.drops++;
    if(p)pbuf_free(p);
}

// Keep public traffic on Direct. The NAT table remembers the original
// lobby address for the return path when the new address is public.
static bool vpn_outbound(struct pbuf *p){
    // A missing profile selects ordinary forwarding. A configured tunnel
    // that is still connecting must never leak its packets to the LAN.
    if(!profile_count)return false;
    if(!vpn.ready)return true;
    uint8_t ip[1500];
    unsigned n=p->tot_len;
    if(n>sizeof ip || pbuf_copy_partial(p,ip,n,0)!=n)return true;
    unsigned h=vpn_header(ip,n);
    if(!h || memcmp(ip+12,&console,4)){vpn.drops++;return true;}
    if(ip[9]==IP_PROTO_TCP && (ip[h+13]&0x17)==2){
        unsigned port=ip[h]*256u+ip[h+1];
        if(port>=3200 && port<=3205 && ipf__syn_drop(&vpn.filter,ipf__get32(ip+16),sys_now())){
            vpn.drops++;return true;
        }
    }
    uint32_t original,target=0;
    memcpy(&original,ip+16,4);
    unsigned port=ip[h+2]*256u+ip[h+3];
    if(ip[9]==6 || ip[9]==17)target=redirect_to(original,port,ip[9]);
    if(!vpn_route(ovpn_info(vpn.client),lwip_ntohl(target?target:original)))return false;
    bool fixed=ip[9]==IP_PROTO_TCP && gamespy_syn(ip+h,n-h);
    if(target){
        compat_tuple(true,original,ip[h]*256u+ip[h+1],port,ip[9],target);
        memcpy(ip+16,&target,4);
    }
    if(target || fixed)ipf__fix_sums(ip,h,ip+h,n-h,ip[9]==6?16:6);
    if(ovpn_send_ip(vpn.client,ip,n,sys_now())==0){
        vpn.tx++;
        panel_game_send(true,ip[9],ip+h,n-h);
#ifdef MAPLE_DCNOW
        if(ip[9]==IP_PROTO_TCP || ip[9]==IP_PROTO_UDP)dc_traffic(active);
        if(dc_enabled && ip[9]==IP_PROTO_UDP && ip[h+2]==0 && ip[h+3]==53 &&
           ip[h+4]*256u+ip[h+5]==n-h)dc_query(ip+h+8,n-h-8);
#endif
    }
    else vpn.drops++;
    return true;
}

static int vpn_send(void *ctx,const uint8_t *data,size_t n){
    if(!vpn.udp || n>2048)return -1;
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,n,PBUF_RAM);
    if(!p)return -1;
    err_t err=pbuf_take(p,data,n);
    if(err==ERR_OK)err=udp_send(vpn.udp,p);
    pbuf_free(p);
    return err==ERR_OK?(int)n:-1;
}

static void vpn_recv(void *ctx,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *from,u16_t port){
    if(vpn.count==6 || p->tot_len>2048 || port!=vpn.config.port || !ip_addr_cmp(from,&vpn.endpoint)){
        pbuf_free(p);vpn.drops++;return;
    }
    vpn.queue[(vpn.first+vpn.count++)%6]=p;
}

static void vpn_resolved(const char *host,const ip_addr_t *ip,void *tag){
    if((uintptr_t)tag!=vpn.generation || !vpn.resolving)return;
    vpn.resolving=false;
    if(ip)vpn.endpoint=*ip;
}

#ifndef VPN_TEST
static int vpn_random(void *ctx,uint8_t *out,size_t n){
    while(n){
        uint32_t word=get_rand_32();
        size_t take=n<4?n:4;
        memcpy(out,&word,take);out+=take;n-=take;
    }
    return 0;
}
#endif

static void vpn_down(uint32_t now,int reason){
    dbg_event("VPN_DOWN",&vpn.endpoint,vpn.config.port,vpn.index,0,vpn.drops,reason);
    if(vpn.ready && peer && !dead)ppp_close(peer,1);
    if(vpn.client)ovpn_free(vpn.client);
    if(vpn.udp)udp_remove(vpn.udp);
    ovpn_conf_free(&vpn.config);
    while(vpn.count)pbuf_free(vpn.queue[(vpn.first+ --vpn.count)%6]);
    unsigned next=profile_count?(vpn.index+1)%profile_count:0;
    uintptr_t generation=vpn.generation+1;
    memset(&vpn,0,sizeof vpn);
    vpn.generation=generation;vpn.index=next;
    vpn.waiting=true;vpn.retry=now+15000;
}

static void vpn_poll(struct netif *sta,bool online_now){
    uint32_t now=sys_now();
    if(!profile_count)return;
    if(!online_now){if(vpn.busy)vpn_down(now,1);return;}
    if(!vpn.busy){
        if(vpn.waiting && (int32_t)(now-vpn.retry)<0)return;
        vpn.waiting=false;vpn.busy=true;vpn.started=now;
#ifndef VPN_TEST
#ifdef M2W_PROFILE_HEADER
        int failed=use_operator_profiles ?
            ovpn_conf_parse(vpn_profiles[vpn.index],&vpn.config) :
            sd_parse_vpn(vpn.index,&vpn.config);
#else
        int failed=sd_parse_vpn(vpn.index,&vpn.config);
#endif
        if(failed){vpn_down(now,2);return;}
#else
        if(ovpn_conf_parse(vpn_profiles[vpn.index],&vpn.config)){vpn_down(now,2);return;}
#endif
        const uint8_t *m=sta->hwaddr;
        snprintf(vpn.config.hwaddr,sizeof vpn.config.hwaddr,"%02x:%02x:%02x:%02x:%02x:%02x",
                 m[0],m[1],m[2],m[3],m[4],m[5]);
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        vpn.resolving=true;
        err_t rc=dns_gethostbyname(vpn.config.host,&vpn.endpoint,vpn_resolved,(void*)++vpn.generation);
        if(rc!=ERR_INPROGRESS)vpn.resolving=false;
    }
    if(vpn.resolving){if(now-vpn.started>15000)vpn_down(now,3);return;}
    if(!vpn.client){
        if(ip_addr_isany(&vpn.endpoint)){vpn_down(now,3);return;}
        vpn.udp=udp_new();
        if(!vpn.udp){vpn_down(now,4);return;}
        udp_bind_netif(vpn.udp,sta);
        if(udp_connect(vpn.udp,&vpn.endpoint,vpn.config.port)!=ERR_OK){vpn_down(now,4);return;}
        udp_recv(vpn.udp,vpn_recv,NULL);
        ovpn_ops_t ops={.send=vpn_send,.ip_in=vpn_receive_ip,.random=vpn_random};
        vpn.client=ovpn_new(&vpn.config,&ops);
        if(!vpn.client){vpn_down(now,5);return;}
        dbg_event("VPN_START",&vpn.endpoint,vpn.config.port,vpn.index,0,0,0);
        ovpn_start(vpn.client,now);
    }
    if(vpn.count){
        uint8_t buf[2048];
        struct pbuf *p=vpn.queue[vpn.first];
        vpn.first=(vpn.first+1)%6;vpn.count--;
        unsigned n=pbuf_copy_partial(p,buf,sizeof buf,0);
        pbuf_free(p);
        ovpn_input(vpn.client,buf,n,now);
    }
    if(now-vpn.tick>=100){ovpn_tick(vpn.client,now);vpn.tick=now;}
    ovpn_state_t state=ovpn_state(vpn.client);
    if(state==OVPN_FAILED || (!vpn.ready && now-vpn.started>=60000)){vpn_down(now,6);return;}
    if(state==OVPN_UP){
        const ovpn_info_t *info=ovpn_info(vpn.client);
        if(!info->ip || info->ip>=0xe0000000 || info->redirect_gateway ||
           (vpn.ready && vpn.assigned.addr!=lwip_htonl(info->ip+1))){vpn_down(now,7);return;}
        if(!vpn.ready){
            vpn.ready=true;vpn.report=now;
            vpn.assigned.addr=lwip_htonl(info->ip+1);
            ip4addr_ntoa_r(&vpn.assigned,vpn.display,sizeof vpn.display);
            dbg_event("VPN_UP",&vpn.assigned,vpn.config.port,vpn.index,info->nroute,0,0);
        }
    }
    if(vpn.ready && now-vpn.report>=10000){
        vpn.report=now;
        dbg_event("VPN_FLOW",&vpn.assigned,0,vpn.tx,vpn.rx,vpn.drops,0);
    }
}
