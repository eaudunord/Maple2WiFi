// Core 0 only. PPPoS is carried in the existing reliable Maple stream.
// Each Dreamcast UDP port has a Wi-Fi-side socket.
#include "netif/ppp/pppos.h"
#include "lwip/udp.h"
#include "lwip/ip4.h"
#include "lwip/inet_chksum.h"
#include "lwip/prot/udp.h"
#include "lwip/sys.h"

static ip_addr_t resolver,console,gateway;
static struct netif serial_net;
static ppp_pcb *peer;
static unsigned active;
static bool network_up,dead,dialing,carrier_lost;
static uint32_t dial_time;
static char line[128];
static unsigned fill;
#define SLOTS 12
#define REMOTES 128
typedef struct {
    struct udp_pcb *socket;
    uint16_t source;
    uint32_t used_at;
    ip_addr_t dns_alias;
    struct {ip_addr_t ip; uint16_t port; uint32_t when;} remote[REMOTES];
} mapping;
static mapping ports[SLOTS];
#define AFO_PORT 7980
static bool afo_active;
static void afo_reset(void);

static void release_port(mapping *m){
    if(m->socket)udp_remove(m->socket);
    memset(m,0,sizeof(*m));
}
static void clear_ports(void){
    afo_reset();
    for(unsigned i=0;i<SLOTS;i++)release_port(ports+i);
}
static void reply_udp(void *arg,struct udp_pcb *sock,struct pbuf *p,
                      const ip_addr_t *src,u16_t port){
    mapping *m=arg;
    uint32_t now=sys_now();
    if(sock!=m->socket || !network_up || p->tot_len>1472 || used(&down)+2*(p->tot_len+40)>CAP)goto out;
    for(unsigned i=0;i<REMOTES;i++){
        bool inbound=afo_active && m->source==AFO_PORT;
        if(!inbound && (m->remote[i].port!=port || !ip_addr_cmp(&m->remote[i].ip,src) ||
           now-m->remote[i].when>120000))continue;
        m->used_at=now;
        ip_addr_t from=port==53 && !inbound?m->dns_alias:*src;
        struct pbuf *b=pbuf_alloc(PBUF_IP,p->tot_len+8,PBUF_RAM);
        if(!b)break;
        struct udp_hdr *h=b->payload;
        h->src=lwip_htons(port);h->dest=lwip_htons(m->source);
        h->len=lwip_htons(b->len);h->chksum=0;
        pbuf_copy_partial(p,(uint8_t*)b->payload+8,p->tot_len,0);
        h->chksum=inet_chksum_pseudo(b,IP_PROTO_UDP,b->len,&from,&console);
        if(!h->chksum)h->chksum=0xffff;
        ip4_output_if_src(b,&from,&console,64,0,IP_PROTO_UDP,&serial_net);
        pbuf_free(b);
        break;
    }
out:
    pbuf_free(p);
}
static mapping *port_for(uint16_t source,uint32_t now){
    mapping *best=NULL;
    for(unsigned i=0;i<SLOTS;i++){
        mapping *m=ports+i;
        if(m->socket && m->source==source)return m;
        if(afo_active && m->source==AFO_PORT)continue;
        if(!best || !m->socket || (best->socket && now-m->used_at>now-best->used_at))best=m;
    }
    if(!best)return NULL;
    release_port(best);
    best->socket=udp_new();
    if(!best->socket)return NULL;
    if(udp_bind(best->socket,IP_ADDR_ANY,source==AFO_PORT?AFO_PORT:0)!=ERR_OK){release_port(best);return NULL;}
    best->source=source;
    udp_recv(best->socket,reply_udp,best);
    return best;
}
#include "afo.h"
// Unrelated Wi-Fi packets continue through the stock lwIP input path.
int maple_input(struct pbuf *p,struct netif *input){
    if(network_up && p->tot_len>=20 && pbuf_get_at(p,9)==IP_PROTO_TCP)
        return afo_tcp(p,input);
    if(input!=&serial_net)return 0;
    uint8_t hdr[68]={0};
    unsigned n=pbuf_copy_partial(p,hdr,sizeof(hdr),0),ihl=(hdr[0]&15)*4;
    if(!network_up || (hdr[0]>>4)!=4 || ihl<20 || n<ihl+8 || hdr[9]!=IP_PROTO_UDP ||
       (hdr[6]&0xbf) || hdr[7] || inet_chksum(hdr,ihl))goto done;
    ip_addr_t dst;
    memcpy(&dst,hdr+16,4);
    if(memcmp(hdr+12,&console,4) || !hdr[16] || hdr[16]==127 || hdr[16]>=224)goto done;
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
    mapping *m=port_for(sport,now);
    if(!m)goto release;
    ip_addr_t target=port==53?resolver:dst;
    if(udp_sendto(m->socket,b,&target,port)!=ERR_OK)goto release;
    if(port==53)m->dns_alias=dst;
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
    pbuf_free(p);
    return 1;
}

static u32_t to_game(ppp_pcb *pcb,const void *bytes,u32_t n,void *ctx){
    if(used(&down)+n>CAP)return 0;
    put(&down,bytes,n);
    return n;
}
static void status_changed(ppp_pcb *pcb,int err,void *ctx){
    network_up=err==PPPERR_NONE;
    dead=!network_up;
}
static void answer(const char *s){
    unsigned n=strlen(s);
    if(used(&down)+n<=CAP)put(&down,(const uint8_t*)s,n);
}
static void begin_ppp(void){
    dialing=false;carrier_lost=false;
    IP4_ADDR(&gateway,10,77,0,1);
    IP4_ADDR(&console,10,77,0,2);
    peer=pppos_create(&serial_net,to_game,status_changed,NULL);
    if(!peer){carrier_lost=true;answer("NO CARRIER\r\n");return;}
    ppp_set_ipcp_ouraddr(peer,&gateway);
    ppp_set_ipcp_hisaddr(peer,&console);
    ppp_set_ipcp_dnsaddr(peer,0,&resolver);
    ppp_set_ipcp_dnsaddr(peer,1,&resolver);
    if(ppp_listen(peer)!=ERR_OK)dead=true;
}
static void hayes(uint8_t c,uint32_t now){
    if(c!='\r' && c!='\n'){
        if(c>=32 && c<127 && fill+1<sizeof(line))line[fill++]=(c>='a'&&c<='z')?c-32:c;
        return;
    }
    line[fill]=0;fill=0;
    char *at=strstr(line,"AT");
    if(!at)return;
    if(at[2]=='D' || strstr(at+2,"DT") || strstr(at+2,"DP")){
        answer("CONNECT 115200\r\n");dialing=true;dial_time=now;
    }else answer("OK\r\n");
}
static void direct_poll(unsigned id,uint32_t now){
    if(active!=id){
        online=0;
        if(peer && !dead){
            if(peer->phase<PPP_PHASE_TERMINATE)ppp_close(peer,1);
            if(!dead)return;
        }
        if(peer && ppp_free(peer)!=ERR_OK)return;
        peer=NULL;network_up=dead=dialing=carrier_lost=false;fill=0;
        clear_ports();
        reset_stream();
        online=active=id;
    }
    if(!id)return;
    if(dead){
        if(ppp_free(peer)!=ERR_OK)return;
        peer=NULL;dead=false;carrier_lost=true;clear_ports();answer("NO CARRIER\r\n");
    }
    if(dialing && now-dial_time>=500000)begin_ppp();
    static uint8_t buf[512];  // core 0 only, leave stack room for PPP and Wi-Fi
    unsigned n=used(&up);
    if(!n || used(&down)>CAP-4096)return;
    if(n>sizeof(buf))n=sizeof(buf);
    take(&up,buf,n);
    unsigned i=0;
    while(i<n && !peer){
        if(dialing){
            if(buf[i]=='\n' || buf[i]=='\r'){i++;continue;}
            begin_ppp();
            if(!peer)return;
        }else hayes(buf[i++],now);
    }
    if(peer && i<n)pppos_input(peer,buf+i,n-i);
}
