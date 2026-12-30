// Run only against a disposable local server with a synthetic profile.
#include <stdint.h>
#include <sys/random.h>
static int vpn_random(void *arg,uint8_t *out,size_t len){
    return getrandom(out,len,0)==(ssize_t)len?0:-1;
}
#define VPN_TEST
#include "test_split.c"

static uint8_t update_key[32];
static ip_addr_t patch_host;
static bool patch_enabled=true;
static struct {int running;} updater;
#define get_rand_64() 1
#include "redirect_update.h"
static void test_redirects(void){
    static const uint8_t packet[]={82,83,80,49,97,98,99,100,101,102,103,104,172,17,18,2,146,185,135,179,37,28,6,172,17,1,1,146,185,135,179,37,28,17,67,192,38,235,231,98,69,118,135,113,26,242,238,213,30,174,105,254,177,226,37,217,245,111,124,242,144,154,195,219,202,180};
    IP4_ADDR(&patch_host,192,0,2,11);
    memcpy(rule_update.query,"RUL1abcdefgh",12);
    rule_update.pending=true;
    for(int i=0;i<4;i++){
        struct pbuf *p=pbuf_alloc(PBUF_RAW,sizeof packet,PBUF_RAM);
        assert(p && !pbuf_take(p,packet,sizeof packet));
        if(i==0)((uint8_t*)p->payload)[13]^=1;
        if(i==1)network_up=true;
        rules_recv(NULL,NULL,p,&patch_host,i==2?1234:DBG_PORT);
        network_up=false;
        if(i<3)assert(!fixes.updated && redirect_count==15);
    }
    assert(fixes.updated==1 && redirect_count==2 && !rule_update.pending);
    assert(redirect_to(lwip_htonl(0xac110101),9500,17)==lwip_htonl(0x92b987b3));
    puts("Authenticated redirect update, bad signature, wrong sender port and live-session guard passed");
}
static int fd;
static err_t loop_udp(struct netif *net,struct pbuf *p,const ip_addr_t *dst){
    uint8_t buf[2048];
    unsigned n=pbuf_copy_partial(p,buf,sizeof buf,0);
    assert(n>28 && buf[9]==17);
    assert(send(fd,buf+28,n-28,0)==n-28);
    return ERR_OK;
}
static void step(void){
    uint8_t buf[2048];
    int n=recv(fd,buf,sizeof buf,MSG_DONTWAIT);
    if(n>0){
        struct pbuf *p=pbuf_alloc(PBUF_RAW,n,PBUF_RAM);
        assert(p && pbuf_take(p,buf,n)==ERR_OK);
        vpn_recv(NULL,vpn.udp,p,&vpn.endpoint,vpn.config.port);
    }
    vpn_poll(&wifi,true);
    tick(1);
    usleep(5000);
}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--no-profiles")){
        profile_count=0;
        split_main(1,argv);
        vpn_poll(&wifi,true);
        assert(!vpn.busy && !vpn.client && !vpn.udp);
        puts("VPN-capable firmware without profiles uses ordinary game networking");
        return 0;
    }
    lwip_init();afo_init();test_redirects();
    ip_addr_t ip,mask,gw;
    IP4_ADDR(&ip,198,51,100,11);IP4_ADDR(&mask,255,255,255,0);
    IP4_ADDR(&gw,198,51,100,1);resolver=gw;
    netif_add(&wifi,&ip,&mask,&gw,NULL,init_wifi,ip4_input);
    netif_set_default(&wifi);netif_set_up(&wifi);netif_set_link_up(&wifi);
#ifdef M2W_SPLIT
    to_game_ip=1;
    game_lan=&wifi;game_ready=true;
    game_lease=ip;game_mask=mask;game_router=gw;
    IP4_ADDR(&game_ip,198,51,100,98);
#endif
    wifi.output=loop_udp;wifi.hwaddr[0]=2;
    fd=socket(AF_INET,SOCK_DGRAM,0);
    struct sockaddr_in local={.sin_family=AF_INET,.sin_port=htons(19091),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    assert(fd>=0 && !connect(fd,(struct sockaddr*)&local,sizeof local));
    tick(1);
    put(&up,(uint8_t*)"ATDT1\r",6);tick(1);
    assert(carrier_lost && !dialing && !peer);
    for(int i=0;i<1500 && !vpn.ready;i++)step();
    assert(vpn.ready);
    put(&up,(uint8_t*)"ATDT1\r",6);tick(1);
    assert(dialing);
    client=pppos_create(&dc,emit,event,NULL);
    assert(client);
    client->ipcp_wantoptions.cflag=client->ipcp_allowoptions.cflag=0;
    ppp_set_auth(client,PPPAUTHTYPE_PAP,"test","local-only");
    assert(ppp_connect(client,0)==ERR_OK);
    for(int i=0;i<1500 && !(network_up && client_up);i++)step();
    assert(network_up && client_up && ip_addr_cmp(netif_ip4_addr(&dc),&console));
    assert(lwip_ntohl(console.addr)==0x0a580003 && lwip_ntohl(gateway.addr)==0x0a580004);
    assert(vpn_route(ovpn_info(vpn.client),0x0a590005));
    assert(!vpn_route(ovpn_info(vpn.client),0xc0000201));
    assert(peer->lcp_gotoptions.neg_upap);
    assert(peer->vj_enabled && peer->ipcp_gotoptions.neg_vj && peer->ipcp_hisoptions.neg_vj);
    assert(!peer->ipcp_gotoptions.cflag && !peer->vj_comp.compressSlot);
    puts("VPN, local PAP, PPP, explicit VJ slot IDs and pushed routes OK");
    struct udp_pcb *s=udp_new();
    assert(s && udp_bind(s,&console,27960)==ERR_OK);
    int port=4567;
    udp_recv(s,receive_test,&port);
    IP4_ADDR(&expected_udp,10,88,0,1);
    size=28+256;
    memset(wire+28,0xb5,256);
    struct pbuf *b=pbuf_alloc(PBUF_TRANSPORT,256,PBUF_RAM);
    assert(b && pbuf_take(b,wire+28,256)==ERR_OK);
    assert(udp_sendto_if_src(s,b,&expected_udp,port,&dc,&console)==ERR_OK);
    pbuf_free(b);
    for(int i=0;i<600 && !rx_count;i++)step();
    printf("Tunnel tx %u rx %u drops %u\n",vpn.tx,vpn.rx,vpn.drops);
    assert(rx_count==1 && vpn.tx==1 && vpn.rx==1);
    assert(active==1 && vpn_game_session==active);
    assert(!strcmp(game_route(active),"VPN"));
    udp_remove(s);
    unsigned before=fixes.corrected;
    dc_tcp(1,expected_udp,3290,4500,TCP_SYN|TCP_PSH,7,0);
    assert(vpn.tx==2 && fixes.corrected==before+1);
    puts("Routed OpenVPN GameSpy correction passed");
    wifi.output=capture;
    ip_addr_t old,remote;
    IP4_ADDR(&old,172,17,18,2);IP4_ADDR(&remote,146,185,135,179);
    // Same PPP session, as when backing out of an Ooga Booga lobby.
    assert(dc_tcp(1,remote,1029,15204,TCP_ACK,1,0));
    assert(dc_tcp(1,remote,1029,15204,TCP_FIN|TCP_ACK,2,0));
    assert(dc_tcp(1,remote,1030,53,TCP_SYN,3,0));
    assert(vpn_game_session==active);
    assert(dc_tcp(1,remote,1031,15204,TCP_SYN,4,0));
    assert(!vpn_game_session && vpn.ready);
    assert(!strcmp(game_route(active),"DIRECT"));
    dc_tcp(1,expected_udp,1032,15204,TCP_SYN,5,0);
    assert(vpn_game_session==active);
    assert(dc_tcp(1,remote,1031,15204,TCP_ACK|TCP_PSH,6,43));
    assert(!vpn_game_session);
    dc_tcp(1,expected_udp,1032,15204,TCP_ACK,7,0);
    assert(!vpn_game_session);
    dc_tcp(1,expected_udp,1032,15204,TCP_ACK|TCP_PSH,8,16);
    assert(vpn_game_session==active);
    puts("Same-session VPN and Direct lobby display changes passed");
    unsigned nat=dc_tcp(1,old,3200,9500,TCP_SYN,1,0);
#ifdef M2W_SPLIT
    assert(nat==3200);check_tcp_wire(game_ip,remote,nat,9500);
    assert(!vpn_game_session);
#else
    assert(nat);check_tcp_wire(ip,remote,nat,9500);
#endif
    assert(!dc_tcp(1,old,3200,9500,TCP_SYN,1,0));
    ms+=1001;
    assert(dc_tcp(1,old,3200,9500,TCP_SYN,1,0)==nat);
    serial_net.output=capture;
    from_wifi(&remote,9500,nat,true);
    check_tcp_wire(old,console,9500,3200);
    vpn_poll(&wifi,false);
    tick(1);
    assert(!network_up && !vpn.ready && !vpn.client && !vpn.udp && !peer);
    vpn_poll(&wifi,true);
    assert(vpn.waiting && !vpn.busy);
    puts("Power Smash redirect, reverse NAT, duplicate SYN, VPN loss and backoff OK");
}
