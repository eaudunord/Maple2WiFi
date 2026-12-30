// Real lwIP and PPP peers with an in-memory Ethernet interface.
#ifdef M2W_DCLOAD
#define time_us_32() (sys_now()*1000u)
#include "../game/dcload/transfer.h"
#endif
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
static void packet_fixes(ip_addr_t peer,bool tcp){
    unsigned len=tcp?51:49,port=tcp?5011:12079,proto=tcp?6:17;
    struct pbuf *p=pbuf_alloc(PBUF_IP,len,PBUF_RAM);
    uint8_t *seg=p->payload;
    memset(seg,0,len);eth_set(seg,port);eth_set(seg+2,port);
    if(tcp){
        seg[12]=0x50;seg[13]=0x18;seg[20]=1;
    }else{
        eth_set(seg+4,len);seg[8]=0x20;seg[11]=0x25;seg[12]=4;
        IP4_ADDR(&daytona_wan,198,51,100,40);
        memcpy(seg+40,&daytona_wan.addr,4);
    }
    uint16_t sum=inet_chksum_pseudo(p,proto,len,&peer,&game_ip);
    memcpy(seg+(tcp?16:6),&sum,2);
    struct netif sim={0};sim.output=capture;sim.mtu=1500;
    assert(ip4_output_if_src(p,&peer,&game_ip,64,0,proto,&sim)==ERR_OK);
    pbuf_free(p);p=pbuf_alloc(PBUF_RAW,size,PBUF_RAM);
    assert(!pbuf_take(p,wire,size));size=0;ip4_input(p,&wifi);
    uint8_t *rx=eth_reply+36;
    assert(!memcmp(rx+(tcp?21:13),&peer,4));
    if(!tcp)assert(!memcmp(rx+40,&console,4));
    p=pbuf_alloc(PBUF_RAW,len,PBUF_RAM);
    assert(!pbuf_take(p,rx,len) && !inet_chksum_pseudo(p,proto,len,&peer,&console));
    pbuf_free(p);down.tail=down.head;
}
static void bba_arp(ip_addr_t src){
    memset(eth_buf,0,42);memcpy(eth_buf+6,eth_dc,6);
    memcpy(eth_buf+12,"\x08\x06\x00\x01\x08\x00\x06\x04\x00\x01",10);
    memcpy(eth_buf+22,eth_dc,6);memcpy(eth_buf+28,&src,4);memcpy(eth_buf+38,&game_router,4);
    eth_input(42);
}
// Verify the single-allocation path against the regular lwIP input path.
static void bba_compare(ip_addr_t src,ip_addr_t dst){
    const unsigned lengths[]={0,1,31,255,467,468,469,1420};
    for(unsigned proto=6;proto<=17;proto+=11)
    for(unsigned ihl=20;ihl<=60;ihl+=20)
    for(unsigned i=0;i<sizeof lengths/sizeof *lengths;i++){
        unsigned hdr=proto==6?20:8,len=hdr+lengths[i],n=ihl+len;
        memset(eth_buf,0,sizeof eth_buf);memcpy(eth_buf+6,eth_dc,6);
        eth_set(eth_buf+12,0x800);
        uint8_t *h=eth_buf+14,*seg=h+ihl;
        h[0]=0x40+ihl/4;h[8]=64;h[9]=proto;eth_set(h+2,n);
        memcpy(h+12,&src,4);memcpy(h+16,&dst,4);
        uint16_t check=inet_chksum(h,ihl);memcpy(h+10,&check,2);
        eth_set(seg,27001);eth_set(seg+2,27002);
        if(proto==6){seg[12]=0x50;seg[13]=i%2?0x0a:0x10;}else eth_set(seg+4,len);
        for(unsigned j=hdr;j<len;j++)seg[j]=(uint8_t)(j*7+i);
        struct pbuf *payload=pbuf_alloc(PBUF_RAW,len,PBUF_RAM);
        assert(payload && !pbuf_take(payload,seg,len));
        check=inet_chksum_pseudo(payload,proto,len,&src,&dst);
        pbuf_free(payload);
        if(!check && proto==17)check=0xffff;
        memcpy(seg+(proto==6?16:6),&check,2);
        struct pbuf *packet=pbuf_alloc(PBUF_RAW,n,PBUF_RAM);
        assert(packet && !pbuf_take(packet,h,n));
        size=0;assert(maple_input(packet,&serial_net) && size==20+len);
        uint8_t expected[1500];memcpy(expected,wire,size);
        // IP ID and its checksum advance independently on each send.
        size=0;eth_input(n+14);
        assert(size==20+len && !inet_chksum(wire,20));
        if(proto==6){
            assert(wire[33]==(i%2?0x02:0x10));
            payload=pbuf_alloc(PBUF_RAW,len,PBUF_RAM);
            assert(payload && !pbuf_take(payload,wire+20,len));
            assert(!inet_chksum_pseudo(payload,6,len,&game_ip,&dst));
            pbuf_free(payload);
        }
        assert(!memcmp(wire,expected,4) && !memcmp(wire+6,expected+6,4) &&
               !memcmp(wire+12,expected+12,size-12));
        seg[0]^=1;size=0;eth_input(n+14);assert(!size);
    }
    puts("BBA single buffer TCP/UDP, IP options, lengths and corrupt checksum passed");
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
#ifdef M2W_DCLOAD
    if(argc==2 && !strcmp(argv[1],"--dcload")){
        ip_addr_t pc;
        IP4_ADDR(&pc,192,168,0,25);
        uint8_t q[16]={3,192,224,128,'D','C','0','1',0,0,0,0,1,2,3,4},r[24];
        uint8_t open[]={2,192,224,128,77,50,0,0,1,0,0,9};
        assert(!exchange_frame(open,12,time_us_32()) && !desired);
        dev_reply(q,r,time_us_32());assert(!be32(r+16));
        q[11]=2;dev_reply(q,r,0);assert(!be32(r+16));
        dev_publish(dcip.addr,UINT32_MAX-10);
        dev_reply(q,r,UINT32_MAX-10);
        assert(dev_enabled(0) && !dev_enabled(5000000));
        q[11]=3;
        for(unsigned i=0;i<=900;i++){
            dev_reply(q,r,i*1000000u);
            assert(dev_enabled(i*1000000u));
        }
        dev_publish(0,900000001);assert(!dev_enabled(900000001));
        dev_publish(dcip.addr,time_us_32());q[11]=2;dev_reply(q,r,time_us_32());
        assert(!memcmp(r,"\x05\xe0\xc0\x81" "DC01",8) && be32(r+8)==0x01020304 &&
               be32(r+12)==2 && !memcmp(r+16,&dcip,4) && !be32(r+20));
        assert(!exchange_frame(open,12,time_us_32()) && desired && desired==dev_token);
        direct_poll(desired,time_us_32());
        assert(exchange_frame(open,12,time_us_32())==12 && reply[11]==4 && active==dev_token);
        to_game_ip=1;
        from_wifi(&remote,33000,53535,0);
        from_wifi(&pc,33000,53534,0);
        from_wifi(&pc,33000,53535,1);
        assert(!used(&down));
        from_wifi(&pc,33000,53535,0);
        assert(!used(&down) && !dev_client);
        test_udp="VERS\0\2\0\3\0\0\0\0";test_udp_bytes=12;
        from_wifi(&remote,33000,53535,0);assert(!used(&down) && !dev_client);
        from_wifi(&pc,33000,53535,0);
        assert(used(&down)==56 && dev_client==pc.addr);
        ip_addr_t other=pc;IP4_ADDR(&other,192,168,0,26);
        from_wifi(&other,33000,53535,0);assert(used(&down)==56);
        q[11]=3;dev_reply(q,r,time_us_32());assert(!memcmp(r+20,&pc,4));
        uint8_t data[16]={3,192,224,128,77,50,0,1,2,0,1,4,0};
        assert(exchange_frame(data,16,time_us_32())==12 && used(&down)==56);
        assert(exchange_frame(data,16,time_us_32())==12 && used(&up)==1);
        data[0]=2;data[7]=2;data[10]=0;
        assert(exchange_frame(data,12,time_us_32())==68 && !used(&down));
        assert(!memcmp(reply+56,"VERS",4));
        q[11]=1;dev_reply(q,r,time_us_32());
        from_wifi(&pc,33000,53535,0);assert(!used(&down) && !dev_enabled(time_us_32()));
        transfer t={0};
        uint8_t cmd[1452]={0};
        memcpy(cmd,"VERS\0\2\0\3",8);
        assert(accept_command(&t,cmd,12,1234));
        memcpy(cmd,"LBIN\x0c\x01\0\0\0\0\x05\xa1",12);
        assert(!accept_command(&t,cmd,12,555));
        assert(accept_command(&t,cmd,12,1234));
        memcpy(cmd,"PBIN",4);cmd[11]=160;
        assert(!accept_command(&t,cmd,1451,1234));
        assert(accept_command(&t,cmd,1452,1234));
        cmd[7]=1;assert(!accept_command(&t,cmd,1452,1234));
        memcpy(cmd,"EXEC\x0c\x01\0\0\0\0\0\0",12);
        assert(!accept_command(&t,cmd,12,1234));
        t.complete=1;assert(accept_command(&t,cmd,12,1234));
        cmd[11]=1;assert(!accept_command(&t,cmd,12,1234));
        puts("dcload lease, Ethernet filtering, retry, credit and upload contract passed");
        return 0;
    }
#endif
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
    bba_compare(dcip,remote);
    packet_fixes(remote,false);packet_fixes(remote,true);
    assert(fixes.daytona && fixes.self && fixes.k2);
    uint8_t msg[53]={0};eth_set(msg,12079);eth_set(msg+2,12079);eth_set(msg+4,53);
    compat_in(msg,53,20,17,remote.addr,dcip.addr);assert(!msg[13]);
    memcpy(msg+8," +B!",4);compat_in(msg,53,20,17,remote.addr,dcip.addr);
    assert(!memcmp(msg+45,&remote,4));
    puts("Daytona roster, join, 2K2 challenge and transport checksums passed");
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
    ip_addr_t legacy;
    IP4_ADDR(&legacy,172,17,1,14);packet(1,9500,43,0,NULL,&legacy);
    IP4_ADDR(&legacy,172,17,1,1);packet(1,9500,44,0,NULL,&legacy);
    IP4_ADDR(&legacy,172,16,0,21);packet(1,9500,45,0,NULL,&legacy);
    puts("Three UDP redirects sharing one replacement and port passed");
    IP4_ADDR(&legacy,203,179,41,98);
    assert(dc_tcp(1,legacy,4567,9500,TCP_SYN|TCP_PSH,123,0)==4567);
    assert(fixes.synpsh && fixes.corrected && wire[33]==TCP_SYN);
    check_tcp_wire(dcip,afo_server,4567,9500);
    unsigned hits=fixes.corrected;
    gamespy_enabled=false;
    assert(dc_tcp(1,legacy,4567,9500,TCP_SYN|TCP_PSH,123,0)==4567);
    assert(fixes.corrected==hits && wire[33]==(TCP_SYN|TCP_PSH));
    gamespy_enabled=true;
    for(unsigned f=0;f<256;f++){
        uint8_t tcp[39]={0},expected[39];
        tcp[12]=0x80;tcp[13]=f;
        memset(tcp+20,0x5e,19);
        memcpy(expected,tcp,sizeof tcp);
        if(f==10)expected[13]=2;
        assert(gamespy_syn(tcp,sizeof tcp)==(f==10));
        assert(!memcmp(tcp,expected,sizeof tcp));
        tcp[12]=0x81;tcp[13]=f;
        assert(!gamespy_syn(tcp,sizeof tcp));
    }
    puts("GameSpy exact flags, options, payload, disabled mode and PPP/BBA checksums passed");
    check_tcp_wire(dcip,afo_server,4567,9500);
    IP4_ADDR(&legacy,45,79,32,243);
    assert(!dc_tcp(1,legacy,4568,8888,TCP_SYN,123,0) && fixes.blocked);
    // A DHCP Discover that would elicit a local offer must sit untouched
    // while the DCNet TAP socket is connecting, even on a configured LAN.
    dcnet_enabled=true;desired=active=ethernet_token=99;eth_start();
    up.tail=up.head;down.tail=down.head;
    uint8_t discover[44+sizeof req]={0},*h=discover+16;
    eth_set(discover,sizeof discover-2);memset(discover+2,255,6);
    memcpy(discover+8,eth_dc,6);eth_set(discover+14,0x800);
    h[0]=0x45;h[8]=64;h[9]=17;memset(h+16,255,4);
    eth_set(h+2,28+sizeof req);eth_set(h+20,68);eth_set(h+22,67);
    eth_set(h+24,8+sizeof req);memcpy(h+28,req,sizeof req);
    uint16_t check=inet_chksum(h,20);memcpy(h+10,&check,2);
    tunnel.state=T_LOOKUP;tunnel.start=ms*1000;
    put(&up,discover,sizeof discover);direct_poll(99,ms*1000);
    assert(!network_up && !bba_dhcp && !used(&down) && used(&up)==sizeof discover);
    tunnel_stop();dcnet_enabled=false;eth_start();direct_poll(99,ms*1000);
    assert(network_up && bba_dhcp && used(&down) && !used(&up));
    puts("Split DHCP bypassed on DCNet and answered locally on Direct");
    netif_set_link_down(&wifi);assert(!game_live());
    puts("Split ARP, DHCP collision, conflict, isolation, BBA, PPP, DNS, TCP and AFO passed");
    return 0;
}
