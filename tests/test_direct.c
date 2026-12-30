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
static ip_addr_t expected_udp;
static void receive_test(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *addr,u16_t port){
    assert(port==*(int*)arg);
    assert(p->tot_len==size-28 && !pbuf_memcmp(p,0,wire+28,p->tot_len));
    assert(ip_addr_cmp(addr,&expected_udp));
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
    else if(port==53)remote=gateway;
    expected_udp=remote;
    if(live)memcpy(b->payload,live,n);
    else for(unsigned j=0;j<n;j++)((uint8_t*)b->payload)[j]=j;
    size=0;
    assert(udp_sendto_if_src(s,b,&remote,port,&dc,&console)==ERR_OK);
    pbuf_free(b);
    for(int i=0;i<50 && !size;i++)tick(id);
    ip_addr_t wire_dest=port==53 && !target?resolver:remote;
#ifdef M2W_SPLIT
    if(port==9500 && target)IP4_ADDR(&wire_dest,146,185,135,179);
#endif
    assert(size==28+n && !memcmp(wire+16,&wire_dest,4));
#ifdef M2W_SPLIT
    assert(!memcmp(wire+12,&game_ip,4));
    assert(wire[20]*256u+wire[21]==27960);
#else
    assert(!memcmp(wire+12,netif_ip4_addr(&wifi),4));
#endif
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
static const char *test_udp="peer";
static unsigned test_udp_bytes=4;
static void from_wifi(const ip_addr_t *src,uint16_t sport,uint16_t dport,bool tcp){
    struct netif sim={0};
    sim.output=capture;sim.mtu=1500;
    const ip_addr_t *dst=netif_ip4_addr(&wifi);
#ifdef M2W_SPLIT
    extern int to_game_ip;
    if(to_game_ip)dst=&game_ip;
#endif
    struct pbuf *b=pbuf_alloc(PBUF_IP,tcp?20:8+test_udp_bytes,PBUF_RAM);
    assert(b);
    memset(b->payload,0,b->len);
    if(tcp){
        struct tcp_hdr *t=b->payload;
        t->src=lwip_htons(sport);t->dest=lwip_htons(dport);
        TCPH_HDRLEN_FLAGS_SET(t,5,TCP_SYN|TCP_ACK);
        t->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,20,src,dst);
    }else{
        struct udp_hdr *u=b->payload;
        u->src=lwip_htons(sport);u->dest=lwip_htons(dport);u->len=lwip_htons(b->len);
        memcpy((uint8_t*)b->payload+8,test_udp,test_udp_bytes);
        u->chksum=inet_chksum_pseudo(b,IP_PROTO_UDP,b->len,src,dst);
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
    dbg_init();
    assert(ip_addr_isany(&dbg.host));
    IP4_ADDR(&dbg.host,198,51,100,21);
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
    for(unsigned j=1;j<SLOTS;j++)assert(port_for(j,ms++));
    assert(!port_for(30000,ms));
    for(unsigned j=0;j<SLOTS;j++)ports[j].used_at=ms-120001;
    from_wifi(&opponent,30123,7980,false);
    assert(size==32 && !memcmp(wire+28,"peer",4));
    assert(!used(&down));
    down.head=down.tail+CAP-FLOW_RESERVE;
    from_wifi(&opponent,30123,7980,false);
    assert(!size && flow_count==1);
    down.tail=down.head;
    drain_console();
    assert(!flow_count && size==32 && !memcmp(wire+28,"peer",4));
    assert(!memcmp(wire+16,&console,4) && !memcmp(wire+12,&opponent,4));
    assert(wire[22]*256+wire[23]==7980);
    serial_net.output=saved;
    assert(port_for(7980,ms)->socket->local_port==7980);
    assert(dbg.raw==2 && dbg.rx==2 && dbg.passed==2);
    packet(id,7981,24,91,NULL,NULL);
    assert(dbg.tx==1);
    ms+=100;
    dbg_poll(&wifi);
    assert(size>28 && size<sizeof(wire) && wire[22]*256+wire[23]==DBG_PORT);
    assert(!memcmp(wire+16,&dbg.host,4));
    wire[size]=0;
    assert(strstr((char*)wire+28,"WIFI7980") && strstr((char*)wire+28,"UDP_TO_PPP"));
    assert(strstr((char*)wire+28,"UDP_TX") && strstr((char*)wire+28,"TCP_SYN_TX"));
    if(getenv("M2W_TEST_LOG"))printf("%s",wire+28);
    size=0;
    ms+=2000;
    dbg_poll(&wifi);
    assert(size>28 && !memcmp(wire+28,"M2W1 seq=2 ",11));
    udp_remove(dbg.pcb);
    memset(&dbg,0,sizeof(dbg));
    clear_ports();
    assert(!afo_active && !flows[0].wan_port);
    puts("AFO TCP redirect, return path, inbound UDP 7980 and teardown passed");
}

// Outgoing packets travel over the same PPPoS path as game traffic.
// Return packets are captured immediately before the server PPP framing.
static unsigned dc_tcp(unsigned id,ip_addr_t dst,unsigned sport,unsigned dport,
                       unsigned flags,unsigned seq,unsigned len){
    struct pbuf *b=pbuf_alloc(PBUF_IP,20+len,PBUF_RAM);
    assert(b);
    memset(b->payload,0,b->len);
    struct tcp_hdr *t=b->payload;
    t->src=lwip_htons(sport);t->dest=lwip_htons(dport);t->seqno=lwip_htonl(seq);
    TCPH_HDRLEN_FLAGS_SET(t,5,flags);
    for(unsigned i=0;i<len;i++)((uint8_t*)b->payload)[20+i]=(uint8_t)i;
    t->chksum=inet_chksum_pseudo(b,IP_PROTO_TCP,b->len,&console,&dst);
    size=0;
    assert(ip4_output_if_src(b,&console,&dst,64,0,IP_PROTO_TCP,&dc)==ERR_OK);
    pbuf_free(b);
    for(int i=0;i<60 && !size;i++)tick(id);
    return size?wire[20]*256u+wire[21]:0;
}
static void check_general_tcp(unsigned id){
    clear_ports();
    ip_addr_t old,game,lan,local=*netif_ip4_addr(&wifi);
    IP4_ADDR(&old,63,251,242,131);IP4_ADDR(&game,192,0,2,47);IP4_ADDR(&lan,198,51,100,93);
    unsigned plain=dc_tcp(id,old,2000,443,TCP_SYN,1,0);
    check_tcp_wire(local,old,plain,443);
    assert(!afo_active);
    unsigned a=dc_tcp(id,lan,2000,443,TCP_SYN,1,0);
    check_tcp_wire(local,lan,a,443);
    assert(a && plain!=a && !afo_active);
    unsigned lobby=dc_tcp(id,old,1027,8080,TCP_SYN,2,0);
    check_tcp_wire(local,afo_server,lobby,8080);
    assert(afo_active);
    next_port=NAT_END-1;
    unsigned match=dc_tcp(id,game,1028,9500,TCP_SYN,3,0);
    check_tcp_wire(local,game,match,9500);
    assert(match==NAT_END-1 && match!=lobby && match!=a);
    assert(match==dc_tcp(id,game,1028,9500,TCP_SYN,3,0));
    unsigned shared=dc_tcp(id,afo_server,1027,8080,TCP_SYN,4,0);
    assert(shared>=NAT_FIRST && shared!=lobby && shared!=plain && shared!=a);
    netif_output_fn saved=serial_net.output;
    serial_net.output=capture;
    from_wifi(&lan,9500,match,true);assert(!size);
    // A blocked Dreamcast must not pin lwIP buffers or reorder replies.
    assert(!flow_count && !used(&down));
    down.head=down.tail+CAP-FLOW_RESERVE;
    unsigned rejected=flow.overflow;
    for(unsigned j=0;j<FLOW_DEPTH;j++){
        from_wifi(&game,9500,match,true);
        assert(!size && flow_count==j+1);
        drain_console();assert(flow_count==j+1);
    }
    from_wifi(&game,9500,match,true);
    assert(!size && flow.overflow==rejected+1);
    down.tail=down.head;
    for(unsigned j=0;j<FLOW_DEPTH;j++){
        size=0;drain_console();
        check_tcp_wire(game,console,9500,1028);
    }
    assert(!flow_count);
    from_wifi(&game,9501,match,true);assert(!size);
    from_wifi(&game,9500,match,true);check_tcp_wire(game,console,9500,1028);
    assert(!afo_replied);
    from_wifi(&afo_server,8080,shared,true);check_tcp_wire(afo_server,console,8080,1027);
    assert(!afo_replied);
    from_wifi(&afo_server,8080,lobby,true);check_tcp_wire(old,console,8080,1027);
    assert(afo_replied);
    from_wifi(&lan,443,a,true);check_tcp_wire(lan,console,443,2000);
    serial_net.output=saved;
    assert(dc_tcp(id,game,1028,9500,TCP_ACK|TCP_PSH,4,1460)==match && size==1500);
    struct pbuf *t=pbuf_alloc(PBUF_RAW,1480,PBUF_RAM);
    assert(t && !pbuf_take(t,wire+20,1480) && !inet_chksum_pseudo(t,IP_PROTO_TCP,1480,&local,&game));
    for(unsigned i=0;i<1460;i++)assert(wire[i+40]==(uint8_t)i);
    pbuf_free(t);
    // An occupied table must not kill an active game for a new SYN.
    for(unsigned j=5;j<NAT_TCP_MAX;j++)assert(dc_tcp(id,game,3000+j,80,TCP_SYN,j,0));
    assert(!dc_tcp(id,game,5000,80,TCP_SYN,0,0));
    assert(dc_tcp(id,game,1028,9500,TCP_ACK,1464,0)==match);
    assert(dc_tcp(id,lan,2000,443,TCP_RST,2,0)==a);
    assert(dc_tcp(id,game,5000,80,TCP_SYN,0,0));
    unsigned fresh=dc_tcp(id,game,1028,9500,TCP_SYN,123,0);
    assert(fresh && fresh!=match);
    serial_net.output=capture;
    from_wifi(&game,9500,match,true);assert(!size);
    // A delayed SYN-ACK after the handshake window must not revive a flow.
    for(unsigned j=0;j<NAT_TCP_MAX;j++)if(flows[j].wan_port==fresh)flows[j].last=ms-240001;
    from_wifi(&game,9500,fresh,true);assert(!size);
    from_wifi(&afo_server,8080,lobby,true);check_tcp_wire(old,console,8080,1027);
    clear_ports();
    from_wifi(&afo_server,8080,lobby,true);assert(!size);
    serial_net.output=saved;
    packet(id,53,24,1,NULL,&lan);
    packet(id,53,24,1,NULL,NULL);
    packet(id,53,24,1,NULL,&resolver);
    assert(udp_mapping(27960,ms,true)!=port_for(27960,ms));
    // Bindings for the Pico's own lwIP clients must not enter TCP NAT.
    struct pbuf *local_tcp=pbuf_alloc(PBUF_RAW,40,PBUF_RAM);
    assert(local_tcp);
    uint8_t *hdr=local_tcp->payload;
    memset(hdr,0,40);hdr[0]=0x45;hdr[9]=IP_PROTO_TCP;hdr[22]=0xc0;
    memcpy(hdr+16,&local,4);
    assert(!maple_input(local_tcp,&wifi));
    pbuf_free(local_tcp);
    clear_ports();
    puts("General TCP, AFO second server, LAN, tuple isolation, payload, capacity and DNS passed");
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
#include "ppp_cases.h"
#ifdef TEST_VJ
#include "vj_cases.h"
#endif
int main(int argc,char **argv){
    lwip_init();
    afo_init();
    ip_addr_t ip,mask,gw;
    IP4_ADDR(&ip,198,51,100,11);IP4_ADDR(&mask,255,255,255,0);IP4_ADDR(&gw,198,51,100,1);
    IP4_ADDR(&resolver,46,101,91,123);
    netif_add(&wifi,&ip,&mask,&gw,NULL,init_wifi,ip4_input);
    netif_set_default(&wifi);netif_set_up(&wifi);netif_set_link_up(&wifi);
#ifndef M2W_VPN
    if(getenv("M2W_PAP_CASE")){check_pap_dial();return 0;}
#endif
    // Pre-dial AFO snapshot, converted from the Flycast DMA word order.
    uint8_t sample[]={6,0xc0,0xe0,0x80,'A','F','O','1',4,16,0,1,
        1,144,0,0,0,30,0,2,0,0,2,0,3,0,0,0};
    assert(!monitor_receive(sample,sizeof(sample)-1));
    sample[20]=8;
    assert(!monitor_receive(sample,sizeof sample));
    sample[20]=0;
    assert(monitor_receive(sample,sizeof sample));
    ms+=100;
    dbg_poll(&wifi);
    assert(!size && !desired && !online && !cached);
    IP4_ADDR(&dbg.host,198,51,100,12);
    dbg_poll(&wifi);
    assert(size>28 && size<sizeof wire && wire[22]*256+wire[23]==DBG_PORT);
    wire[size]=0;
    assert(strstr((char*)wire+28,"AFO4 stage=boot tick=400 timer=0 reads=30 writes=2 enabled=0 resets=2 errors=0 post=3 setup=0 get=0 put=0\n"));
    assert(!monitor_pending && !active && !network_up);
    uint8_t ps[]={6,0xc0,0xe0,0x80,'P','S','0','1',4,16,0,1,
                  2,129,0,1,0,0,0,0,8,1,1,63,0,0,0,4};
    assert(!monitor_receive(ps,sizeof(ps)-1));
    ps[21]=3;
    assert(!monitor_receive(ps,sizeof ps));
    ps[21]=1;
    assert(monitor_receive(ps,sizeof ps));
    ms+=110;dbg_poll(&wifi);wire[size]=0;
    assert(strstr((char*)wire+28,"PS_DTE module=1 polls=641 opens=1 api=1 get=1 put=1 status=1 event=1 timer_return=1 ticks=1 submit=0 seq=0 tx=0 rx=0 closes=0 state=1 op=0 closing=0 connect=0\n"));
    assert(!monitor_pending && !active && !network_up);
    // Revision 10 Dream Passport after dial dispatch, captured in Flycast with BBA.
    uint8_t browser[]={6,0xc0,0xe0,0x80,'P','S','0','1',4,16,0,1,
                       0,129,0xd9,1,0,204,1,1,8,2,1,3,0,1,0,12};
    assert(monitor_receive(browser,sizeof browser));
    ms+=110;dbg_poll(&wifi);wire[size]=0;
    assert(strstr((char*)wire+28,"PS_DTE module=2 polls=129 opens=1 api=0 get=1 put=1 status=0 event=0 timer_return=0 ticks=55553 submit=204 seq=257 tx=0 rx=1 closes=0 state=3 op=0 closing=0 connect=0\n"));
    assert(!monitor_pending && !active && !network_up);
    uint8_t ext[96]={23,0xc0,0xe0,0x80,'A','F','O','1',5,84,0,1};
    memcpy(ext+12,sample+12,16);
    ext[29]=8;
    memcpy(ext+32,"ATZ\r\xcf\xcb\x8d\x8a",8);
    ext[31]=1;
    assert(!monitor_receive(ext,sizeof ext));
    ext[31]=0;
    assert(monitor_receive(ext,sizeof ext));
    ms+=110;
    dbg_poll(&wifi);
    assert(size>28 && size<sizeof wire && wire[22]*256+wire[23]==DBG_PORT);
    wire[size]=0;
    assert(strstr((char*)wire+28,"AT6 offset=0 total=8 stop=0 data=41545a0dcfcb8d8a\n"));
    assert(!monitor_pending && !active && !network_up);
    if(getenv("M2W_MONITOR_LOG"))printf("%s",wire+28);
    udp_remove(dbg.pcb);
    memset(&dbg,0,sizeof dbg);
    size=0;
    for(unsigned id=1;id<=6;id++){
        tick(id);
        if(id==1)IP4_ADDR(&dbg.host,198,51,100,21);
        char *cmd="ATZ\r\natdt555\r\n";
        put(&up,(uint8_t*)cmd,strlen(cmd));tick(id);
        char got[40]={0};assert(used(&down)<40);take(&down,(uint8_t*)got,used(&down));
        assert(!strcmp(got,"OK\r\nCONNECT 115200\r\n"));
        client=pppos_create(&dc,emit,event,NULL);assert(client);
#ifdef TEST_VJ
        if(id<6)vj_client_options(id);
#endif
        ppp_set_usepeerdns(client,1);
        assert(ppp_connect(client,0)==ERR_OK);
        for(int i=0;i<1500 && !(network_up && client_up);i++)tick(id);
        assert(network_up && client_up && ip_addr_cmp(netif_ip4_addr(&dc),&console));
        assert(!peer->lcp_gotoptions.neg_upap); // PAP declined, same call
        assert(client->ipcp_gotoptions.dnsaddr[0]==resolver.addr);
        if(id==1){
            assert(negotiation.stream[0].frames && negotiation.stream[1].frames);
            unsigned seen=0;
            while(negotiation.queued){
                ms+=110;dbg_poll(&wifi);
                assert(size>28 && size<=1180);wire[size]=0;
                char *log=(char*)wire+28;
                if(strstr(log,"DC>PICO LCP"))seen|=1;
                if(strstr(log,"PICO>DC LCP"))seen|=2;
                if(strstr(log,"DC>PICO IPCP"))seen|=4;
                if(strstr(log,"PICO>DC IPCP"))seen|=8;
                if(getenv("M2W_MONITOR_LOG"))printf("%s",log);
            }
            assert(seen==15);
            uint8_t pap[]={126,255,3,192,35,1,1,0,8,1,65,1,66,0,0,126};
            for(unsigned k=0;k<sizeof pap;k++)trace_serial(0,pap+k,1);
            assert(!negotiation.queued);
            network_up=false;
            for(unsigned k=0;k<sizeof pap;k++)trace_serial(0,pap+k,1);
            network_up=true;
            assert(negotiation.queued==1 && !negotiation.records[0].n);
            negotiation.queued=0;
            udp_remove(dbg.pcb);memset(&dbg,0,sizeof dbg);
        }
        if(id==6){
            assert(!watch.supported && !watch.misses);
            // A healthy PPP peer stays up indefinitely with no game packets.
            for(int k=0;k<18000;k++)tick(id);
            assert(network_up && watch.supported && !watch.quiet && peer->lcp_echo_number>=10);
            // Stall Maple delivery. A queued probe must not count as a miss.
            for(int k=0;k<9000;k++){
                ms+=10;sys_check_timeouts();direct_poll(id,ms*1000);
            }
            assert(network_up && used(&down) && !watch.misses);
            tick(id);tick(id);
            assert(network_up && !watch.in_flight);
            // Simulate a game which abandoned PPP but still drains every
            // Maple response. The adapter must stop presence and allow redial.
            unsigned start_idle=ms;
            while(network_up && ms-start_idle<50000){
                ms+=10;last_poll=ms*1000;sys_check_timeouts();
                direct_poll(id,ms*1000);
                if(network_up)down.tail=down.head;
            }
            assert(!network_up && ms-start_idle>=44900 && ms-start_idle<45200);
            direct_poll(id,ms*1000);
            assert(!peer && carrier_lost && active==id);
            assert(used(&down)==12);
            take(&down,(uint8_t*)got,12);assert(!memcmp(got,"NO CARRIER\r\n",12));
            put(&up,(const uint8_t*)"ATDT555\r",8);direct_poll(id,ms*1000);
            assert(dialing);
            ppp_close(client,1);assert(ppp_free(client)==ERR_OK);client=NULL;
            tick(0);
            puts("PPP echo verified idle, stalled Maple delivery, abandoned worker and redial");
            continue;
        }
        if(id==2){
            // Older clients may not implement Echo-Reply. Do not assume
            // carrier loss from silence alone on an unproven connection.
            for(int k=0;k<9000;k++){
                ms+=10;sys_check_timeouts();direct_poll(id,ms*1000);
                down.tail=down.head;
            }
            assert(network_up && watch.quiet && !watch.supported && watch.attempts==3);
        }
        if(id==1 && argc==2 && !strcmp(argv[1],"--live"))live_browser(id);
#ifdef TEST_VJ
        check_vj(id);
#endif
        packet(id,53,37,1,NULL,NULL);
        packet(id,27950,70,2,NULL,NULL);
        for(unsigned i=3;i<80;i++)packet(id,27960,i==3?1472:110,i,NULL,NULL);
        if(id==1){check_flags();check_control();check_padding();check_afo(id);check_general_tcp(id);check_invalid();check_browser(id);}
        if(id==3)check_renegotiation(id);
        if(id>=4){
            // Command-looking payload, malformed escape and ordinary flags
            // cannot drop carrier. Split the genuine escape over many polls.
            static const char noise[]="\176\377\003\041+++ATH0\r\176+++ATH1\r\176+++ATZH1\r\176";
            put(&up,(const uint8_t*)noise,sizeof noise-1);tick(id);
            assert(network_up && !hanging_up);
            const char *capture=getenv("M2W_HANGUP_CAPTURE");
            uint8_t serial[9];
            if(capture && id==4){
                FILE *file=fopen(capture,"rb");
                assert(file && fread(serial,1,9,file)==9 && fgetc(file)==EOF);
                fclose(file);
                assert(!memcmp(serial,"+++ATZH0\r",9));
                put(&up,serial,3);tick(id);ms+=100;
            }else for(int j=0;j<3;j++){put(&up,(const uint8_t*)"+",1);tick(id);}
            if(id==5){
                ms+=1001;direct_poll(id,ms*1000);
                assert(used(&down)==4);
                take(&down,(uint8_t*)got,4);assert(!memcmp(got,"OK\r\n",4));
            }
            const char *end=getenv("M2W_COMBINED_HANGUP")?"ATZH0\rATDT555\r":id==4?"ath0\rATDT555\r":"\r\nATZ\rATDT555\r";
            if(capture && id==4){
                put(&up,serial+3,6);direct_poll(id,ms*1000);
                assert(hanging_up && !network_up);
                direct_poll(id,ms*1000);
                assert(!peer && modem_idle && !hanging_up && !network_up);
                puts("Flycast capture carrier down and idle");
                put(&up,(const uint8_t*)"ATDT555\r",8);
            }else put(&up,(const uint8_t*)end,strlen(end));
            direct_poll(id,ms*1000);
            if(!capture || id!=4){
                assert(hanging_up && !network_up && used(&up)==8);
                direct_poll(id,ms*1000);
            }
            assert(!modem_idle);
            assert(!peer && !hanging_up && dialing && !used(&up));
            for(unsigned j=0;j<SLOTS;j++)assert(!ports[j].socket);
            for(unsigned j=0;j<NAT_TCP_MAX;j++)assert(!flows[j].wan_port);
            memset(got,0,sizeof got);assert(used(&down)<sizeof got);
            take(&down,(uint8_t*)got,used(&down));
            assert(!strcmp(got,"OK\r\nCONNECT 115200\r\n"));
            ppp_close(client,1);
            assert(ppp_free(client)==ERR_OK);client=NULL;
            tick(0);
            puts("Hayes hangup and coalesced redial passed");
            continue;
        }
        if(id==2){
            // Lose the carrier mid-game without a PPP termination handshake.
            // The last acknowledged exchange was 65535. A stale CLOSE
            // cannot disconnect the session, the wrapped CLOSE must.
            session=515;expected=0;desired=online=id;cached=12;
            previous[8]=2;
            uint8_t close_req[]={2,0xc0,0xe0,0x80,2,3,255,255,3,0,0,1};
            assert(!exchange_frame(close_req,12,ms*1000) && desired==id);
            close_req[6]=close_req[7]=0;
            put(&up,(const uint8_t*)"\176",1);
            assert(!exchange_frame(close_req,12,ms*1000) && desired==id);
            assert(requested_session(ms*1000)==id);
            for(int poll=0;poll<32 && used(&up);poll++)direct_poll(id,ms*1000);
            assert(!requested_session(ms*1000));
            direct_poll(0,ms*1000);
            assert(exchange_frame(close_req,12,ms*1000)==12 && closed_token==id);
            assert(exchange_frame(close_req,12,ms*1000)==12);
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
    // Reproduce the silent gameplay trace with a deterministic virtual clock.
    IP4_ADDR(&dbg.host,198,51,100,21);
    tick(4);
    put(&up,(const uint8_t*)"ATDT555\r",8);
    tick(4);
    uint32_t start=ms;
    for(unsigned i=0;i<6200 && !carrier_lost;i++)tick(4);
    assert(carrier_lost && !network_up && !peer);
    assert(ms-start>=60500 && ms-start<=60520);
    assert(negotiation.stream[0].bytes==0 && negotiation.stream[1].frames==10);
    for(unsigned i=0;i<10;i++){
        const struct TraceRecord *r=negotiation.records+i;
        assert(r->dir && r->proto==0xc021 && r->code==1);
        assert(r->ms==start+500+6000*i);
    }
    puts("Silent peer reproduced ten LCP requests and carrier loss after 60 seconds");
}

u32_t sys_jiffies(void){return ms;}
