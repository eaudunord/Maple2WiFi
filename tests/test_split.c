// Real lwIP and PPP peers with an in-memory Ethernet interface.
#define main legacy_main
#include "test_direct.c"
#undef main
#include "lan.h"

int to_game_ip;
static unsigned local_rx,arp_rx;
static err_t mac_output(struct netif *n,struct pbuf *p){
    uint8_t frame[42];
    if(pbuf_copy_partial(p,frame,sizeof frame,0)==42 && frame[21]==2){
        assert(!memcmp(frame+28,&game_ip,4) && !memcmp(frame+22,n->hwaddr,6));
        arp_rx++;
    }
    return ERR_OK;
}
static void local(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *s,u16_t port){
    local_rx++;pbuf_free(p);
}
static void wait_lan(void){
    for(int i=0;i<150;i++){ms+=100;lan_poll(&wifi);sys_check_timeouts();}
}
static void arp(ip_addr_t ip){
    uint8_t frame[42]={0};
    memset(frame,255,6);frame[6]=4;
    memcpy(frame+12,"\x08\x06\x00\x01\x08\x00\x06\x04\x00\x01",10);
    frame[22]=4;memcpy(frame+28,&game_router,4);memcpy(frame+38,&ip,4);
    struct pbuf *p=pbuf_alloc(PBUF_RAW,42,PBUF_RAM);
    assert(p && pbuf_take(p,frame,42)==ERR_OK && wifi.input(p,&wifi)==ERR_OK);
}
static void bba_query(ip_addr_t src,ip_addr_t dst){
    memset(eth_buf,0,48);memcpy(eth_buf+6,eth_dc,6);eth_set(eth_buf+12,0x800);
    uint8_t *h=eth_buf+14;
    h[0]=0x45;h[8]=64;h[9]=17;eth_set(h+2,30);
    memcpy(h+12,&src,4);memcpy(h+16,&dst,4);
    uint16_t sum=inet_chksum(h,20);memcpy(h+10,&sum,2);
    eth_set(h+20,12345);eth_set(h+22,53);eth_set(h+24,10);
    size=0;eth_input(44);
}
static void bba_arp(ip_addr_t src){
    memset(eth_buf,0,42);memcpy(eth_buf+6,eth_dc,6);
    memcpy(eth_buf+12,"\x08\x06\x00\x01\x08\x00\x06\x04\x00\x01",10);
    memcpy(eth_buf+22,eth_dc,6);memcpy(eth_buf+28,&src,4);memcpy(eth_buf+38,&game_router,4);
    eth_input(42);
}
// Optional offline emulator peer. One hex Maple request per line. The
// controller supplies the bus and clock, with no physical network access.
static int maple_peer(void){
    char line[1052];
    uint8_t q[524];
    while(fgets(line,sizeof line,stdin)){
        unsigned len=strcspn(line,"\r\n");
        if(len<24 || len>sizeof(q)*2 || len%8)return 2;
        for(unsigned i=0;i<len/2;i++)
            if(sscanf(line+i*2,"%2hhx",q+i)!=1)return 2;
        ms+=17;
        unsigned n=process_frame(q,len/2,ms);
        if(desired && active!=desired && ethernet_token==desired){
            active=desired;
            eth_start();
            online=active;
        }
        if(active && online==active)eth_poll();
        printf("MAPLE ");
        for(unsigned i=0;i<n;i++)printf("%02x",reply[i]);
        putchar('\n');
        fflush(stdout);
    }
    return 0;
}
#ifdef VPN_TEST
int split_main(int argc,char **argv){
#else
int main(int argc,char **argv){
#endif
    lwip_init();afo_init();
    ip_addr_t ip,mask,gw,remote,dcip,old;
    IP4_ADDR(&ip,192,168,0,45);IP4_ADDR(&mask,255,255,255,0);IP4_ADDR(&gw,192,168,0,1);
    IP4_ADDR(&dcip,192,168,0,98);IP4_ADDR(&remote,192,0,2,25);
    IP4_ADDR(&old,63,251,242,131);IP4_ADDR(&resolver,192,0,2,53);
    netif_add(&wifi,&ip,&mask,&gw,NULL,init_wifi,ethernet_input);
    wifi.flags=NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHARP;
    wifi.hwaddr_len=6;wifi.hwaddr[0]=2;wifi.linkoutput=mac_output;
    netif_set_default(&wifi);netif_set_up(&wifi);netif_set_link_up(&wifi);
    lan_start(&wifi);lan_poll(&wifi);
    assert(!game_live());arp(dcip);assert(!arp_rx);
    wait_lan();assert(game_live() && game_ip.addr==dcip.addr);
    if(argc==2 && !strcmp(argv[1],"--maple-peer"))return maple_peer();
    arp(dcip);assert(arp_rx==1 && netif_ip4_addr(&wifi)->addr==ip.addr);
    struct udp_pcb *local_socket=udp_new();
    assert(udp_bind(local_socket,IP_ADDR_ANY,7980)==ERR_OK);
    udp_recv(local_socket,local,NULL);
    to_game_ip=1;from_wifi(&remote,3000,7980,false);assert(!local_rx && !size);
    to_game_ip=0;from_wifi(&remote,3000,7980,false);assert(local_rx==1);
    to_game_ip=1;
    struct etharp_hdr conflict={0};
    memcpy(&conflict.sipaddr,&dcip,4);conflict.shwaddr.addr[0]=6;
    acd_arp_reply(&wifi,&conflict);acd_arp_reply(&wifi,&conflict);
    assert(!game_live() && ip_conflict && netif_ip4_addr(&wifi)->addr==ip.addr);
    netif_set_addr(&wifi,&dcip,&mask,&gw);lan_poll(&wifi);
    assert(game_collision && !game_live());
    from_wifi(&remote,3000,7980,false);assert(local_rx==1);
    netif_set_addr(&wifi,&ip,&mask,&gw);
    lan.mode=LAN_STATIC;memcpy(lan.ip,&dcip,4);wait_lan();assert(game_live());
    // Raw dial is the sole local game-side TCP exception. Simulate a
    // SYN/ACK with the exact peer tuple and verify its source address.
    tunnel.state=T_LOOKUP;tunnel.generation=1;
    tunnel_resolved("test",&remote,(void*)(uintptr_t)1);
    assert(tunnel.pcb && size>=40 && !memcmp(wire+12,&dcip,4));
    const unsigned port=eth_u16(wire+20);
    uint32_t seq;memcpy(&seq,wire+24,4);
    from_wifi(&remote,1234,port,true);assert(!size && tunnel.state==T_CONNECT);
    struct pbuf *ack=pbuf_alloc(PBUF_IP,20,PBUF_RAM);
    struct tcp_hdr *t=ack->payload;memset(t,0,20);
    t->src=lwip_htons(RALLY_PORT);t->dest=lwip_htons(port);t->seqno=lwip_htonl(42);
    t->ackno=lwip_htonl(lwip_ntohl(seq)+1);t->wnd=lwip_htons(4096);
    TCPH_HDRLEN_FLAGS_SET(t,5,TCP_SYN|TCP_ACK);
    t->chksum=inet_chksum_pseudo(ack,IP_PROTO_TCP,20,&remote,&dcip);
    assert(ip4_output_if_src(ack,&remote,&dcip,64,0,IP_PROTO_TCP,&wifi)==ERR_OK);
    ip4_input(ack,&wifi);
    assert(tunnel.state==T_DATA);
    tcp_abort(tunnel.pcb);tunnel_stop();down.tail=down.head;
    eth_start();assert(console.addr==dcip.addr && gateway.addr==gw.addr);
    uint8_t req[244]={1,1,6};memcpy(req+28,eth_dc,6);
    memcpy(req+236,"\x63\x82\x53\x63\x35\x01\x01\xff",8);eth_dhcp(req,sizeof req);
    assert(!memcmp(eth_reply+60,&dcip,4) && !memcmp(eth_reply+44+240+23,&gw,4) && !memcmp(eth_reply+44+240+29,&resolver,4));
    down.tail=down.head;
    from_wifi(&remote,3000,7980,false);
    assert(local_rx==1 && used(&down)==48 && !memcmp(eth_reply+32,&dcip,4));
    down.tail=down.head;
    from_wifi(&remote,3000,80,true);
    assert(used(&down)==56 && !memcmp(eth_reply+32,&dcip,4));
    down.tail=down.head;
    ip_addr_t manual,other;
    IP4_ADDR(&manual,192,168,0,93);IP4_ADDR(&other,192,168,7,22);
    assert(!memcmp(eth_reply+8,eth_gw,6));
    bba_query(manual,gw);assert(!size && !bba_held); // DHCP pinned
    bba_query(dcip,gw);assert(size==30 && !memcmp(wire+16,&gw,4));
    bba_reset();eth_start();
    bba_arp(ip);bba_arp(gw);bba_arp(other);
    assert(!bba_selected && game_live() && !bba_override.addr);
    bba_arp(manual);assert(!game_live() && bba_held==42 && !used(&down));
    wait_lan();eth_poll();
    assert(!bba_held && used(&down)==44 && console.addr==manual.addr);
    assert(game_live() && game_ip.addr==manual.addr && netif_ip4_addr(&wifi)->addr==ip.addr);
    down.tail=down.head;
    bba_query(manual,remote);assert(size==30 && !memcmp(wire+12,&manual,4) && !memcmp(wire+16,&remote,4));
    bba_query(dcip,remote);assert(!size && console.addr==manual.addr);
    bba_reset();wait_lan();assert(game_ip.addr==dcip.addr && game_live());
    eth_start();bba_query(manual,gw);
    assert(!size && bba_held==44);wait_lan();eth_poll();
    assert(!bba_held && size==30 && !memcmp(wire+12,&manual,4));
    bba_reset();wait_lan();eth_start();bba_arp(manual);lan_poll(&wifi);
    memcpy(&conflict.sipaddr,&manual,4);acd_arp_reply(&wifi,&conflict);
    assert(!game_live() && ip_conflict && netif_ip4_addr(&wifi)->addr==ip.addr);
    bba_reset();wait_lan();eth_start();bba_force=true;
    bba_query(manual,gw);assert(size==30 && !bba_held && !bba_override.addr);
    assert(!memcmp(wire+12,&dcip,4) && !memcmp(wire+16,&resolver,4));
    bba_query(manual,remote);assert(size==30 && !memcmp(wire+16,&resolver,4));
    from_wifi(&remote,3000,7980,false);assert(!memcmp(eth_reply+32,&manual,4));
    bba_force=false;bba_reset();
    down.tail=down.head;eth_active=network_up=false;
    memset(&serial_net,0,sizeof serial_net);
    tick(1);char cmd[]="ATDT555\r";put(&up,(uint8_t*)cmd,strlen(cmd));tick(1);down.tail=down.head;
    client=pppos_create(&dc,emit,event,NULL);assert(client);
    ppp_set_usepeerdns(client,1);assert(ppp_connect(client,0)==ERR_OK);
    for(int i=0;i<1500 && !(network_up && client_up);i++)tick(1);
    assert(network_up && client_up && netif_ip4_addr(&dc)->addr==dcip.addr);
    packet(1,27960,56,25,NULL,NULL);packet(1,53,44,53,NULL,NULL);
    assert(dc_tcp(1,remote,12345,80,TCP_SYN,123,0)==12345);
    check_tcp_wire(dcip,remote,12345,80);
    assert(dc_tcp(1,old,6543,8080,TCP_SYN,123,0)==6543);
    check_tcp_wire(dcip,afo_server,6543,8080);assert(afo_active);
    netif_set_link_down(&wifi);assert(!game_live());
    puts("Split ARP, DHCP collision, conflict, isolation, BBA, PPP, DNS, TCP and AFO passed");
    return 0;
}
