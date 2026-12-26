// Real lwIP PPPoS peers over the transport rings. A fake Wi-Fi interface
// captures relayed datagrams and delivers simulated replies through IP input.
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#define LWIP_DONT_PROVIDE_BYTEORDER_FUNCTIONS
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "link.h"
#include "direct.h"
static unsigned ms;
u32_t sys_now(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}
static struct netif wifi,dc;
static ppp_pcb *client;
static unsigned client_up,rx_count;
static uint8_t wire[1600];
static unsigned size;
static err_t capture(struct netif *n,struct pbuf *p,const ip4_addr_t *dest){
    size=pbuf_copy_partial(p,wire,sizeof(wire),0);
    return ERR_OK;
}
static err_t init_wifi(struct netif *n){n->mtu=1500;n->output=capture;return ERR_OK;}
static u32_t emit(ppp_pcb *p,const void *d,u32_t n,void *c){
    assert(used(&up)+n<=CAP);put(&up,d,n);return n;
}
static void event(ppp_pcb *p,int err,void *ctx){client_up=!err;}
static void tick(unsigned id){
    ms+=10;sys_check_timeouts();
    direct_poll(id,ms*1000);
    uint8_t buf[192];
    unsigned n=used(&down);if(n>192)n=192;
    if(n && client){take(&down,buf,n);pppos_input(client,buf,n);}
}
static void receive_test(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *addr,u16_t port){
    assert(port==*(int*)arg);
    assert(p->tot_len==size-28 && !pbuf_memcmp(p,0,wire+28,p->tot_len));
    assert(!memcmp(addr,wire+12,4) || port==53);
    rx_count++;pbuf_free(p);
}
static void packet(unsigned id,int port,unsigned n,unsigned server,const uint8_t *live,ip_addr_t *target){
    struct udp_pcb *s=udp_new();
    assert(s && udp_bind(s,&console,27960)==ERR_OK);
    udp_recv(s,receive_test,&port);
    ip_addr_t remote;
    IP4_ADDR(&remote,192,0,2,server);
    struct pbuf *b=pbuf_alloc(PBUF_TRANSPORT,n,PBUF_RAM);
    if(target)remote=*target;
    if(live)memcpy(b->payload,live,n);
    else for(unsigned j=0;j<n;j++)((uint8_t*)b->payload)[j]=j;
    size=0;
    assert(udp_sendto_if_src(s,b,&remote,port,&dc,&console)==ERR_OK);
    pbuf_free(b);
    for(int i=0;i<50 && !size;i++)tick(id);
    assert(size==28+n && !memcmp(wire+16,port==53?&resolver:&remote,4));
    assert(!memcmp(wire+12,netif_ip4_addr(&wifi),4));
    assert(wire[22]*256+wire[23]==port);
    if(live){
        assert(!memcmp(wire+28,live,n));
        int fd=socket(AF_INET,SOCK_DGRAM,0);assert(fd>=0);
        struct sockaddr_in sa={.sin_family=AF_INET};
        memcpy(&sa.sin_addr,wire+16,4);memcpy(&sa.sin_port,wire+22,2);
        struct timeval timeout={5,0};
        assert(!setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout)));
        assert(!connect(fd,(struct sockaddr*)&sa,sizeof(sa)));
        assert(send(fd,wire+28,n,0)==n);
        int got=recv(fd,wire+28,1472,0);close(fd);assert(got>0);
        size=28+got;
        wire[2]=size>>8;wire[3]=size;
        wire[24]=(got+8)>>8;wire[25]=got+8;
        wire[26]=wire[27]=wire[10]=wire[11]=0;
        uint16_t sum=inet_chksum(wire,20);memcpy(wire+10,&sum,2);
    }else for(unsigned j=0;j<n;j++)assert(wire[28+j]==(uint8_t)j);
    // Reverse sender and recipient, preserving IP and UDP checksums.
    for(int i=0;i<4;i++){uint8_t v=wire[12+i];wire[12+i]=wire[16+i];wire[16+i]=v;}
    for(int i=0;i<2;i++){uint8_t v=wire[20+i];wire[20+i]=wire[22+i];wire[22+i]=v;}
    unsigned old=rx_count;
    b=pbuf_alloc(PBUF_RAW,size,PBUF_RAM);pbuf_take(b,wire,size);
    ip4_input(b,&wifi);
    for(int i=0;i<50 && rx_count==old;i++)tick(id);
    assert(rx_count==old+1);udp_remove(s);
}
// Build an IP packet on a simulated NIC and inject its bytes into Wi-Fi.
static void from_wifi(const ip_addr_t *src,uint16_t sport,uint16_t dport,bool tcp){
    struct netif sim={0};
    sim.output=capture;sim.mtu=1500;
    const ip_addr_t *dst=netif_ip4_addr(&wifi);
    struct pbuf *b=pbuf_alloc(PBUF_IP,tcp?20:12,PBUF_RAM);
    assert(b);
    memset(b->payload,0,b->len);
    if(tcp){
        struct tcp_hdr *t=b->payload;
        t->src=lwip_htons(sport);t->dest=lwip_htons(dport);
        TCPH_HDRLEN_FLAGS_SET(t,5,TCP_SYN|TCP_ACK);
        t->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,20,src,dst);
    }else{
        struct udp_hdr *u=b->payload;
        u->src=lwip_htons(sport);u->dest=lwip_htons(dport);u->len=lwip_htons(12);
        memcpy((uint8_t*)b->payload+8,"peer",4);
        u->chksum=inet_chksum_pseudo(b,IP_PROTO_UDP,12,src,dst);
    }
    assert(ip4_output_if_src(b,src,dst,64,0,tcp?IP_PROTO_TCP:IP_PROTO_UDP,&sim)==ERR_OK);
    pbuf_free(b);
    b=pbuf_alloc(PBUF_RAW,size,PBUF_RAM);
    assert(b && pbuf_take(b,wire,size)==ERR_OK);
    size=0;ip4_input(b,&wifi);
}

static void check_tcp_wire(ip_addr_t src,ip_addr_t dst,unsigned sport,unsigned dport){
    assert(size==40 && !inet_chksum(wire,20));
    assert(!memcmp(wire+12,&src,4) && !memcmp(wire+16,&dst,4));
    assert(wire[20]*256u+wire[21]==sport && wire[22]*256u+wire[23]==dport);
    struct pbuf *b=pbuf_alloc(PBUF_RAW,20,PBUF_RAM);
    assert(b && pbuf_take(b,wire+20,20)==ERR_OK);
    assert(!inet_chksum_pseudo(b,IP_PROTO_TCP,20,&src,&dst));
    pbuf_free(b);
}

static void check_afo(unsigned id){
    clear_ports();
    assert(!afo_active);
    ip_addr_t old,opponent;
    IP4_ADDR(&old,63,251,242,131);IP4_ADDR(&opponent,192,0,2,91);
    struct pbuf *b=pbuf_alloc(PBUF_IP,20,PBUF_RAM);
    assert(b);
    struct tcp_hdr *t=b->payload;
    memset(t,0,20);
    t->src=lwip_htons(12345);t->dest=lwip_htons(8080);
    TCPH_HDRLEN_FLAGS_SET(t,5,TCP_SYN);
    t->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,20,&console,&old);
    size=0;
    assert(ip4_output_if_src(b,&console,&old,64,0,IP_PROTO_TCP,&dc)==ERR_OK);
    pbuf_free(b);
    for(int i=0;i<50 && !size;i++)tick(id);
    assert(afo_active && size==40);
    uint16_t port=wire[20]*256u+wire[21];
    check_tcp_wire(*netif_ip4_addr(&wifi),afo_server,port,8080);
    // Inspect replies just before PPP framing.
    netif_output_fn saved=serial_net.output;
    serial_net.output=capture;
    from_wifi(&afo_server,8080,port+1,true);
    assert(!size);
    from_wifi(&afo_server,8080,port,true);
    check_tcp_wire(old,console,8080,12345);
    // Even a full browser table must not evict the reserved port.
    for(unsigned j=1;j<=SLOTS+1;j++)assert(port_for(j,ms++));
    from_wifi(&opponent,30123,7980,false);
    assert(size==32 && !memcmp(wire+28,"peer",4));
    assert(!memcmp(wire+16,&console,4) && !memcmp(wire+12,&opponent,4));
    assert(wire[22]*256+wire[23]==7980);
    serial_net.output=saved;
    assert(port_for(7980,ms)->socket->local_port==7980);
    clear_ports();
    assert(!afo_active && !flows[0].wan_port);
    puts("AFO TCP redirect, return path, inbound UDP 7980 and teardown passed");
}

static void check_invalid(void){
    // Bad UDP checksum in an otherwise valid packet. Must not open a mapping.
    clear_ports();
    uint8_t datagram[29]={0x45,0,0,29,0,0,0,0,64,17,0,0,10,77,0,2,
                          192,0,2,1,0x6d,0x38,0x6d,0x38,0,9,0,1,42};
    uint16_t sum=inet_chksum(datagram,20);
    memcpy(datagram+10,&sum,2);
    size=0;
    for(int i=0;i<3;i++){
        struct pbuf *p=pbuf_alloc(PBUF_RAW,sizeof(datagram),PBUF_RAM);
        assert(p && pbuf_take(p,datagram,sizeof(datagram))==ERR_OK);
        assert(maple_input(p,&serial_net)==1);
        if(i==2){assert(size==sizeof(datagram));break;}
        assert(!size);
        for(unsigned j=0;j<SLOTS;j++)assert(!ports[j].socket);
        datagram[27]=0; // checksum omitted
        datagram[25]=i==0?8:9; // bad length, then valid
    }
}
static void check_browser(unsigned id){
    // Fill the reply filter, refresh its oldest entry, then force eviction.
    clear_ports();
    for(unsigned i=1;i<=REMOTES;i++)packet(id,27960,24,i,NULL,NULL);
    packet(id,27960,24,1,NULL,NULL);
    packet(id,27960,24,REMOTES+1,NULL,NULL);
    mapping *m=port_for(27960,ms);
    ip_addr_t first,second;
    IP4_ADDR(&first,192,0,2,1);IP4_ADDR(&second,192,0,2,2);
    int found=0;
    for(unsigned i=0;i<REMOTES;i++){
        found+=ip_addr_cmp(&m->remote[i].ip,&first);
        assert(!ip_addr_cmp(&m->remote[i].ip,&second));
    }
    assert(found==1);
    // An expired or unsolicited reply must never enter the PPP stream.
    unsigned before=used(&down);
    reply_udp(m,m->socket,pbuf_alloc(PBUF_RAW,16,PBUF_RAM),&second,27960);
    assert(used(&down)==before);
    for(unsigned i=0;i<REMOTES;i++)m->remote[i].when=ms-120001;
    reply_udp(m,m->socket,pbuf_alloc(PBUF_RAW,16,PBUF_RAM),&first,27960);
    assert(used(&down)==before);
}
static void live_browser(unsigned id){
    static const uint8_t dns[]="\x4d\x50\x01\0\0\x01\0\0\0\0\0\0"
        "\x06master\x0bquake3arena\x03""com\0\0\x01\0\x01";
    static const uint8_t request[]="\xff\xff\xff\xffgetservers 43 empty full";
    packet(id,53,sizeof(dns)-1,1,dns,NULL);
    uint8_t *answer=wire+28+sizeof(dns)-1;
    assert(size>=28+sizeof(dns)-1+16 && !memcmp(wire+28,dns,2));
    assert(!memcmp(answer,"\xc0\x0c\0\x01\0\x01",6) && answer[10]==0 && answer[11]==4);
    ip_addr_t master;
    memcpy(&master,answer+12,4);
    printf("Live PPP DNS result: %s\n",ipaddr_ntoa(&master));
    packet(id,27950,sizeof(request)-1,2,request,&master);
    assert(size>=56 && !memcmp(wire+28,"\xff\xff\xff\xffgetserversResponse\\",23));
    printf("Live master via PPP: %u bytes, %u entries\n",size-28,(size-28-22-7)/7);
}
int main(int argc,char **argv){
    lwip_init();
    afo_init();
    ip_addr_t ip,mask,gw;
    IP4_ADDR(&ip,198,51,100,11);IP4_ADDR(&mask,255,255,255,0);IP4_ADDR(&gw,198,51,100,1);
    IP4_ADDR(&resolver,46,101,91,123);
    netif_add(&wifi,&ip,&mask,&gw,NULL,init_wifi,ip4_input);
    netif_set_default(&wifi);netif_set_up(&wifi);netif_set_link_up(&wifi);
    for(unsigned id=1;id<=3;id++){
        tick(id);
        char *cmd="ATZ\r\natdt555\r\n";
        put(&up,(uint8_t*)cmd,strlen(cmd));tick(id);
        char got[40]={0};assert(used(&down)<40);take(&down,(uint8_t*)got,used(&down));
        assert(!strcmp(got,"OK\r\nCONNECT 115200\r\n"));
        client=pppos_create(&dc,emit,event,NULL);assert(client);
        ppp_set_usepeerdns(client,1);
        assert(ppp_connect(client,0)==ERR_OK);
        for(int i=0;i<1500 && !(network_up && client_up);i++)tick(id);
        assert(network_up && client_up && ip_addr_cmp(netif_ip4_addr(&dc),&console));
        assert(client->ipcp_gotoptions.dnsaddr[0]==resolver.addr);
        if(id==1 && argc==2 && !strcmp(argv[1],"--live"))live_browser(id);
        packet(id,53,37,1,NULL,NULL);
        packet(id,27950,70,2,NULL,NULL);
        for(unsigned i=3;i<80;i++)packet(id,27960,i==3?1472:110,i,NULL,NULL);
        if(id==1){check_afo(id);check_invalid();check_browser(id);}
        if(id==2){
            // Lose the carrier mid-game without a PPP termination handshake.
            direct_poll(0,ms*1000);
            assert(!active && !peer && !network_up && !online);
            for(unsigned j=0;j<SLOTS;j++)assert(!ports[j].socket);
            ppp_close(client,1);
            assert(ppp_free(client)==ERR_OK);client=NULL;
            reset_stream();
            puts("Abrupt disconnect cleared all UDP mappings");
            continue;
        }
        ppp_close(client,0);
        for(int i=0;i<1500 && client->phase!=PPP_PHASE_DEAD;i++)tick(id);
        assert(ppp_free(client)==ERR_OK);client=NULL;
        for(int i=0;i<800 && active;i++)tick(0);
        assert(!active && !network_up);
        printf("Session %u passed. %u cumulative UDP round trips\n",id,rx_count);
    }
}

u32_t sys_jiffies(void){return ms;}
