// Core 0 only. PPPoS is carried in the existing reliable Maple stream.
// Each Dreamcast UDP port has a Wi-Fi-side socket.
#include "netif/ppp/pppos.h"
#include "lwip/udp.h"
#include "lwip/ip4.h"
#include "lwip/inet_chksum.h"
#include "lwip/prot/udp.h"
#include "lwip/sys.h"
#include "vj_link.h"

static ip_addr_t resolver,console,gateway;
#ifdef M2W_BBA
static bool eth_active;
#endif
#ifdef M2W_SPLIT
#include "game_address.h"
static struct game_query {uint16_t port,id;uint32_t at;ip_addr_t original;} game_dns[16];
static int game_forward(struct pbuf *,struct netif *);
#endif
static struct netif serial_net;
static ppp_pcb *peer;

// Local virtual ISP only. lwIP validates the PAP frame and clears the password.
// Never use ISP credentials for the VPN or send them to the debug server.
int __wrap_auth_check_passwd(ppp_pcb *pcb,char *user,unsigned userlen,
        char *password,unsigned passwordlen,const char **msg,int *msglen){
    (void)user;(void)userlen;(void)password;(void)passwordlen;
    *msg="";*msglen=0;
    return pcb && pcb==peer && pcb->lcp_gotoptions.neg_upap;
}
static unsigned active;
static bool network_up,dead,dialing,carrier_lost;
static bool hanging_up;
// Some titles keep polling the modem after a confirmed hangup. Keep
// the token alive for redial, but release the front panel and setup.
static bool modem_idle;
static unsigned escape_pos;
static uint32_t escaped_at;
static bool escape_ack;
static uint32_t dial_time;
static char line[128];
static unsigned fill;
#define SLOTS 24
#define REMOTES 128
typedef struct {
    struct udp_pcb *socket;
    uint16_t source;
    uint32_t used_at;
    bool dns_proxy;
    struct {ip_addr_t ip; uint16_t port; uint32_t when;} remote[REMOTES];
} mapping;
static mapping ports[SLOTS];
#define AFO_PORT 7980
static bool afo_active;
#include "stream.h"
static struct {unsigned queued,peak,overflow,failed,flushed,serial_full;} flow;
static struct {
    uint32_t input, next, end;
    unsigned misses, attempts;
    bool supported, in_flight, delivered, quiet;
} watch;
#include "compat.h"
static const char *game_route(unsigned id);
#include "debug_udp.h"
#ifdef MAPLE_DCNOW
#include "dcnow.h"
#endif
#include "flow.h"
#include "afo.h"
static mapping *port_for(uint16_t source,uint32_t now);
static bool direct_unicast(const ip_addr_t *ip){
    uint8_t first=ip4_addr1(ip);
    return netif_default && netif_default!=&serial_net && first && first!=127 && first<224 &&
           !ip4_addr_isbroadcast(ip,netif_default) && !ip_addr_cmp(ip,netif_ip4_addr(netif_default));
}
#ifdef M2W_VPN
#include "vpn.h"
#endif
#include "tcp_nat.h"

static void release_port(mapping *m){
    if(m->socket)udp_remove(m->socket);
    memset(m,0,sizeof(*m));
}
static void clear_ports(void){
    memset(replies,0,sizeof replies);reply_ports=0;
    flow.flushed+=flow_count;
    flow_first=flow_count=0;
    afo_active=afo_replied=false;
    memset(flows,0,sizeof(flows));
#ifdef M2W_SPLIT
    memset(game_dns,0,sizeof game_dns);
#endif
    for(unsigned i=0;i<SLOTS;i++)release_port(ports+i);
}
static void reply_udp(void *arg,struct udp_pcb *sock,struct pbuf *p,
                      const ip_addr_t *src,u16_t port){
    mapping *m=arg;
#ifdef M2W_TIMING
    udp_arrived=TIMING_US;
#endif
    uint32_t now=sys_now();
    bool trace=log_card || !ip_addr_isany(&dbg.host);
    bool delivered=false;
    if(trace && !m->dns_proxy && m->source==AFO_PORT)dbg.rx++;
    if(sock!=m->socket || !network_up || p->tot_len>1472)goto out;
    for(unsigned i=0;i<REMOTES;i++){
        bool inbound=afo_active && !m->dns_proxy && m->source==AFO_PORT;
        if(!inbound && (m->remote[i].port!=port || !ip_addr_cmp(&m->remote[i].ip,src) ||
           now-m->remote[i].when>120000))continue;
        m->used_at=now;
        ip_addr_t from=m->dns_proxy?gateway:*src;
        struct pbuf *b=pbuf_alloc(PBUF_IP,p->tot_len+8,PBUF_RAM);
        if(!b)break;
        struct udp_hdr *h=b->payload;
        h->src=lwip_htons(port);h->dest=lwip_htons(m->source);
        h->len=lwip_htons(b->len);h->chksum=0;
        pbuf_copy_partial(p,(uint8_t*)b->payload+8,p->tot_len,0);
        h->chksum=inet_chksum_pseudo(b,IP_PROTO_UDP,b->len,&from,&console);
        if(!h->chksum)h->chksum=0xffff;
#ifdef M2W_TIMING
        lobby_receive(src,port,m->source,p->tot_len,udp_arrived);
#endif
        err_t rc=send_console(b,&from,0,IP_PROTO_UDP);
        delivered=rc==ERR_OK;
        if(trace && delivered){
            if(!m->dns_proxy && m->source==AFO_PORT)dbg.passed++;
            const char *event="UDP_TO_PPP";
#ifdef M2W_BBA
            if(active && active==ethernet_token)event="UDP_TO_BBA";
#endif
            dbg_event(flow_count?"UDP_QUEUED":event,src,port,m->source,sock->local_port,p->tot_len,rc);
        }
        pbuf_free(b);
        break;
    }
out:
    if(trace && !delivered){
        dbg.drops++;
        dbg_event("UDP_RX_DROP",src,port,m->source,sock->local_port,p->tot_len,-1);
    }
    pbuf_free(p);
}
static mapping *udp_mapping(uint16_t source,uint32_t now,bool proxy){
    mapping *best=NULL;
    for(unsigned i=0;i<SLOTS;i++){
        mapping *m=ports+i;
        if(m->socket && m->source==source && m->dns_proxy==proxy)return m;
        if(afo_active && !m->dns_proxy && m->source==AFO_PORT)continue;
        if(!m->socket || (now-m->used_at>120000 && (!best ||
           (best->socket && now-m->used_at>now-best->used_at))))best=m;
    }
    if(!best)return NULL;
    release_port(best);
    best->socket=udp_new();
    if(!best->socket)return NULL;
    if(udp_bind(best->socket,IP_ADDR_ANY,!proxy && source==AFO_PORT?AFO_PORT:0)!=ERR_OK){release_port(best);return NULL;}
    udp_bind_netif(best->socket,netif_default);
    best->dns_proxy=proxy;
    best->source=source;
    best->used_at=now;
    udp_recv(best->socket,reply_udp,best);
    return best;
}
static mapping *port_for(uint16_t source,uint32_t now){
    return udp_mapping(source,now,false);
}
// Unrelated Wi-Fi packets continue through the stock lwIP input path.
int maple_input(struct pbuf *p,struct netif *input){
#ifdef M2W_SPLIT
    return game_forward(p,input);
#else
    // The lwIP input hook runs before IPv4 strips link padding. PPP permits
    // trailing bytes up to the MRU. Keep all subsequent length/checksum tests.
    if(input==&serial_net && p->tot_len>=20){
        if(p->tot_len>PPP_MRU){pbuf_free(p);return 1;}
        unsigned total=256u*pbuf_get_at(p,2)+pbuf_get_at(p,3);
        if(total>=20 && total<p->tot_len)pbuf_realloc(p,total);
#ifdef M2W_VPN
        if(network_up && peer && vpn_outbound(p)){pbuf_free(p);return 1;}
#endif
    }
    if(network_up && p->tot_len>=20 && pbuf_get_at(p,9)==IP_PROTO_TCP)
        return nat_tcp(p,input);
    if(input!=&serial_net){
        if(afo_active && (log_card || !ip_addr_isany(&dbg.host)) && input==netif_default &&
           p->tot_len>=28 && pbuf_get_at(p,9)==IP_PROTO_UDP)dbg_input(p);
        return 0;
    }
    bool trace=log_card || !ip_addr_isany(&dbg.host);
    bool logged=false;
    uint8_t hdr[68]={0};
    unsigned n=pbuf_copy_partial(p,hdr,sizeof(hdr),0),ihl=(hdr[0]&15)*4;
    if(trace && n>=20 && hdr[9]!=IP_PROTO_UDP){
        ip_addr_t target;
        memcpy(&target,hdr+16,4);
        dbg_event("IP_UNSUPPORTED",&target,0,0,0,p->tot_len,hdr[9]);
    }
    if(!network_up || (hdr[0]>>4)!=4 || ihl<20 || n<ihl+8 || hdr[9]!=IP_PROTO_UDP ||
       (hdr[6]&0xbf) || hdr[7] || inet_chksum(hdr,ihl))goto done;
    ip_addr_t dst;
    memcpy(&dst,hdr+16,4);
    if(memcmp(hdr+12,&console,4) || !direct_unicast(&dst))goto done;
    uint8_t *u=hdr+ihl;
    unsigned sport=u[0]*256+u[1],port=u[2]*256+u[3],len=u[4]*256+u[5];
    if(!sport || !port || len<8 || len>1480 || ihl+len!=p->tot_len ||
       ihl+len!=hdr[2]*256u+hdr[3])goto done;
    // Validate the original pseudo-header before rewriting DNS or touching
    // the reply filter. IPv4 permits UDP senders to omit the checksum.
    struct pbuf *b=pbuf_alloc(PBUF_IP,len,PBUF_RAM);
    if(!b)goto done;
    if(pbuf_copy_partial(p,b->payload,len,ihl)!=len ||
       ((u[6] || u[7]) && inet_chksum_pseudo(b,IP_PROTO_UDP,len,&console,&dst)) ||
       pbuf_remove_header(b,8))goto release;
    uint32_t now=sys_now();
    // Keep gateway DNS separate even if the same console port also talks to
    // the configured resolver directly. Each reply must retain its own source.
    bool dns_proxy=port==53 && ip_addr_cmp(&dst,&gateway);
    mapping *m=udp_mapping(sport,now,dns_proxy);
    if(!m){
        if(trace){
            dbg_event("UDP_NO_SLOT",&dst,port,sport,0,len-8,-1);
            dbg.drops++;logged=true;
        }
        goto release;
    }
    // DNS offered by IPCP is a default. An explicit remote address wins.
    ip_addr_t target=dns_proxy?resolver:dst;
#ifdef M2W_TIMING
    // lwIP may prepend UDP/IP headers in-place during send.
    unsigned status_query=timing_enabled && len==16 && !pbuf_memcmp(b,0,"\\status\\",8);
    unsigned tx_stamp=TIMING_US;
#endif
    err_t rc=udp_sendto_if(m->socket,b,&target,port,netif_default);
#ifdef M2W_TIMING
    if(timing_enabled && rc==ERR_OK){
        if(len==16)lobby_send(&target,port,sport,status_query,tx_stamp);
        if(timing.matched)timing_add(LT_UDP_OUT,TIMING_US-timing.input_stamp);
        else timing.skipped++;
    }
#endif
    if(trace){
        logged=true;
        if(rc==ERR_OK)dbg.tx++;else dbg.drops++;
        dbg_event(rc==ERR_OK?"UDP_TX":"UDP_TX_FAIL",&target,port,sport,m->socket->local_port,len-8,rc);
    }
    if(rc!=ERR_OK)goto release;
    m->used_at=now;
    // Browser queries and gameplay can share a socket. Reuse empty entries
    // first, then evict the least recently contacted destination.
    unsigned slot=0;
    for(unsigned i=0;i<REMOTES;i++){
        if(!m->remote[i].port ||
           (m->remote[i].port==port && ip_addr_cmp(&m->remote[i].ip,&target))){
            slot=i;
            break;
        }
        if(now-m->remote[i].when>now-m->remote[slot].when)slot=i;
    }
    m->remote[slot].ip=target;
    m->remote[slot].port=port;
    m->remote[slot].when=now;
release:
    pbuf_free(b);
done:
    if(trace && !logged && n>=20 && hdr[9]==IP_PROTO_UDP){
        dbg.drops++;
        dbg_event("UDP_TX_DROP",IP_ADDR_ANY,0,0,0,p->tot_len,-1);
    }
    pbuf_free(p);
    return 1;
#endif
}

static u32_t to_game(ppp_pcb *pcb,const void *bytes,u32_t n,void *ctx){
    if(used(&down)+n>CAP){flow.serial_full++;return 0;}
    trace_serial(1,bytes,n);
    put(&down,bytes,n);
    return n;
}
#include "ppp_watch.h"
// IPCP may leave OPENED without terminating the PPP session. lwIP's
// sifdown() drops the netif link without calling the PPP error callback.
static void serial_link_changed(struct netif *net){
    if(!netif_is_link_up(net) && network_up){
        network_up=false;
        clear_ports();
        dbg_event("IPCP_DOWN",&console,0,0,0,0,0);
    }
}
static void status_changed(ppp_pcb *pcb,int err,void *ctx){
    dbg_event(err==PPPERR_NONE?"PPP_UP":"PPP_DOWN",&console,0,0,0,0,err);
    network_up=err==PPPERR_NONE;
    if(network_up)watch_start();
    dead=!network_up;
}
static void answer(const char *s){
    unsigned n=strlen(s);
    if(used(&down)+n<=CAP)put(&down,(const uint8_t*)s,n);
    else flow.serial_full++;
}
// Track only text starting immediately after a flag (or CONNECT). Never
// search inside a PPP payload. PPPoS still receives the original stream.
static bool hangup_byte(uint8_t c,uint32_t now){
    if(c==0x7e){escape_pos=0;escape_ack=false;return false;}
    if(c>='a' && c<='z')c-=32;
    // 6 = H, 7 = Z, 9 = H0 or Z0. Recognize a complete command
    // only after the escape, never a substring in a data frame.
    if(escape_pos<3 && c=='+'){
        if(++escape_pos==3)escaped_at=now;
    }else if(escape_pos==3 && (c=='\r'||c=='\n')){
        return false;
    }else if((escape_pos==3 && c=='A') || (escape_pos==4 && c=='T')){
        escape_pos++;
    }else if(escape_pos==5 && c=='Z')escape_pos=7;
    else if((escape_pos==5 || escape_pos==7) && c=='H')escape_pos=6;
    else if((escape_pos==6 || escape_pos==7) && c=='0')escape_pos=9;
    else if((escape_pos==6 || escape_pos==7 || escape_pos==9) && c=='\r'){
        escape_pos=8;return true;
    }else escape_pos=8;
    return false;
}
#include "tunnel.h"
static const char *game_route(unsigned id){
    if(!id || id!=active)return "IDLE";
    if(tunnel.state==T_DATA)return tunnel.dcnet?"DCNET":"RAW";
    if(!network_up || tunnel.state || dcnet_enabled)return "IDLE";
#ifdef M2W_VPN
    if(vpn_game_session==id && vpn.ready)return "VPN";
#endif
    return "DIRECT";
}
#ifdef M2W_SPLIT
#include "game_forward.h"
#endif
static void begin_ppp(void){
    dialing=false;carrier_lost=false;
    escape_pos=0;escape_ack=false;
    memset(negotiation.stream,0,sizeof negotiation.stream);
    dbg_event("PPP_LISTEN",IP_ADDR_ANY,0,0,0,0,0);
#ifdef M2W_VPN
    if(profile_count){
        if(!vpn.ready){carrier_lost=true;answer("NO CARRIER\r\n");return;}
        vpn.filter=(ipf_t){0};
        console=vpn.assigned;
        gateway.addr=lwip_htonl(lwip_ntohl(console.addr)+1);
    }else
#endif
    {
        IP4_ADDR(&gateway,10,77,0,1);
#ifdef M2W_SPLIT
        console=game_ip;
#else
        IP4_ADDR(&console,10,77,0,2);
#endif
    }
    peer=pppos_create(&serial_net,to_game,status_changed,NULL);
    if(!peer){carrier_lost=true;answer("NO CARRIER\r\n");return;}
    netif_set_link_callback(&serial_net,serial_link_changed);
    // Offer PAP without requiring it. A Configure-Reject can fall back
    // on this call. Never offer to authenticate in the opposite direction.
    peer->lcp_wantoptions.neg_upap=1;
    ppp_set_ipcp_ouraddr(peer,&gateway);
    ppp_set_ipcp_hisaddr(peer,&console);
    ppp_set_ipcp_dnsaddr(peer,0,&resolver);
    ppp_set_ipcp_dnsaddr(peer,1,&resolver);
    if(ppp_listen(peer)!=ERR_OK)dead=true;
}
#ifdef MAPLE_DCNOW
static bool waiting_connect;
#endif
static void modem_connect(uint32_t now){
    dbg_event("DIAL_CONNECT",IP_ADDR_ANY,0,0,0,0,MODEM_BPS);
    answer("CONNECT " MODEM_RATE "\r\n");dialing=true;dial_time=now;
}
static void hayes(uint8_t c,uint32_t now){
    if(c!='\r' && c!='\n'){
        if(c>=32 && c<127 && fill+1<sizeof(line))line[fill++]=(c>='a'&&c<='z')?c-32:c;
        return;
    }
    line[fill]=0;fill=0;
    char *at=strstr(line,"AT");
    if(!at)return;
    if(!dcnet_enabled && rally_number(at+2)){modem_idle=false;tunnel_dial(now,at+2);return;}
    if(at[2]=='D' || strstr(at+2,"DT") || strstr(at+2,"DP")){
        modem_idle=false;
        if(dcnet_enabled){tunnel_dial(now,at+2);return;}
#ifdef M2W_VPN
        if(profile_count && !vpn.ready){carrier_lost=true;answer("NO CARRIER\r\n");return;}
#endif
#ifdef MAPLE_DCNOW
        if(dc_hold(active)){waiting_connect=true;return;}
#endif
        modem_connect(now);
    }else answer("OK\r\n");
}
#ifdef M2W_BBA
#include "virtual_eth.h"
#endif
static void direct_poll(unsigned id,uint32_t now){
    int32_t age=(int32_t)(now-last_poll);
    dbg.poll_age=age>0?(unsigned)age/1000u:0;
    if(active!=id){
        tunnel_stop();
        if(active && online==active)
            dbg_event(closed_token==active?"MAPLE_CLOSE":expired_token==active?"MAPLE_TIMEOUT":
                      "MAPLE_REOPEN",IP_ADDR_ANY,0,active,0,dbg.poll_age,0);
        online=0;
        if(peer && !dead){
            if(peer->phase<PPP_PHASE_TERMINATE)ppp_close(peer,1);
            if(!dead)return;
        }
        if(peer && ppp_free(peer)!=ERR_OK)return;
        peer=NULL;network_up=dead=dialing=carrier_lost=hanging_up=modem_idle=false;fill=0;
#ifdef MAPLE_DCNOW
        waiting_connect=false;
#endif
        clear_ports();
        reset_stream();
#ifdef M2W_VPN
        vpn_game_session=0;
#endif
#ifdef M2W_BBA
        if(eth_active){
            memset(&serial_net,0,sizeof serial_net);
#ifdef M2W_SPLIT
            bba_reset();
            if(!dcnet_enabled && !game_live())id=0;
#endif
        }
        eth_active=false;
        if(id && id==ethernet_token){
            dcnet_bba_token=dcnet_enabled?id:0;
            eth_start();
        }
#endif
        online=active=id;
    }
#ifdef M2W_TIMING
    timing_collect();
#endif
    if(!id)return;
#ifdef M2W_BBA
    if(eth_active){
        if(!dcnet_enabled)eth_poll();
        else if(tunnel.state)tunnel_poll(now);
        else if(used(&up))tunnel_dial(now,NULL);
        return;
    }
#endif
    if(tunnel.state){tunnel_poll(now);return;}
    if(hanging_up && !dead)return;
    watch_poll();
    if(dead){
        if(ppp_free(peer)!=ERR_OK)return;
        peer=NULL;dead=false;modem_idle=true;carrier_lost=!hanging_up;clear_ports();
        answer(hanging_up?"OK\r\n":"NO CARRIER\r\n");
        hanging_up=false;
    }
#ifdef MAPLE_DCNOW
    if(waiting_connect){
        if(dc.preparing)return;
        waiting_connect=false;
        if(closed_token==active){up.tail=up.head;return;}
        modem_connect(now);
    }
#endif
    if(dialing && now-dial_time>=500000)begin_ppp();
    drain_console();
    static uint8_t buf[512];  // core 0 only, leave stack room for PPP and Wi-Fi
    unsigned n=used(&up);
    if(!n && peer && escape_pos==3 && !escape_ack && now-escaped_at>=1000000u){
        answer("OK\r\n");escape_ack=true;
    }
    if(!n || used(&down)>CAP-FLOW_RESERVE)return;
    if(n>sizeof(buf))n=sizeof(buf);
    // Stop at a confirmed hangup. Leave any redial in the ring until lwIP
    // releases the old PCB, even when the commands shared a Maple frame.
    unsigned tail=up.tail;
    for(unsigned j=0;j<n;j++)buf[j]=up.data[(tail+j)&(CAP-1)];
    unsigned i=0;
    while(i<n && !peer && !tunnel.state){
        if(dialing){
            if(buf[i]=='\n' || buf[i]=='\r'){i++;continue;}
            begin_ppp();
            if(!peer){up.tail=tail+n;return;}
        }else hayes(buf[i++],now);
#ifdef MAPLE_DCNOW
        if(waiting_connect){up.tail=tail+i;return;}
#endif
    }
    if(tunnel.state){
        // Only the dial line has been consumed. Binary data may start in
        // this very Maple transfer. Hold it until tcp_write accepts it.
        up.tail=tail+i;
        return;
    }
    bool hang=false;
    if(peer && i<n){
        for(unsigned j=i;j<n;j++)if(hangup_byte(buf[j],now)){
            n=j+1;hang=true;break;
        }
        trace_serial(0,buf+i,n-i);
#ifdef M2W_TIMING
        timing_input(tail+i,n-i);
#endif
        pppos_input(peer,buf+i,n-i);
        watch_input();
#ifdef M2W_TIMING
        timing.matched=0;
#endif
        if(hang){
            dbg_event("MODEM_HANGUP",IP_ADDR_ANY,0,active,0,0,0);
            hanging_up=true;
            if(!dead && peer->phase<PPP_PHASE_TERMINATE)ppp_close(peer,1);
        }
    }
    up.tail=tail+n;
}
