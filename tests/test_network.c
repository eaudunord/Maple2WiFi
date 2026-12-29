// In-memory lwIP network. No host sockets or real router access.
#include <assert.h>
#include <stdbool.h>
#include <string.h>
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/etharp.h"
#include "netif/ethernet.h"
#include "lwip/sys.h"
#ifdef M2W_SPLIT
#include "game_address.h"
#endif
#include "lan.h"
#include "upnp.h"
#ifdef M2W_SPLIT
#define M2W_UPDATE
#include "compat.h"
static unsigned package_progress=2,package_state=1;
enum {PKG_READY=1};
static struct {unsigned prior;const char *disc,*name;} build_report;
static bool afo_active;
#define dbg_event(...) ((void)0)
#define get_rand_32() 12345
#include "wan_lookup.h"
#include "port_plan.h"
#endif

static u32_t ms;
u32_t sys_now(void){return ms;}
u32_t sys_jiffies(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}
static struct netif nic;
static err_t discard(struct netif *n,struct pbuf *p){return ERR_OK;}
static err_t setup(struct netif *n){
    n->flags=NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHARP;
    n->hwaddr_len=6;n->hwaddr[0]=2;n->mtu=1500;
    n->output=etharp_output;n->linkoutput=discard;
    return ERR_OK;
}
static void tick(unsigned count){
    while(count--){
        ms+=100;
        sys_check_timeouts();
        netif_poll_all();
        lan_poll(&nic);
    }
}
static void check_static(void){
#ifdef M2W_SPLIT
    ip_addr_t host,mask,router;
    IP4_ADDR(&host,192,0,2,41);IP4_ADDR(&mask,255,255,255,0);IP4_ADDR(&router,192,0,2,1);
    netif_set_addr(&nic,&host,&mask,&router);
    netif_set_link_up(&nic);
    lan.mode=LAN_UPNP;
    lan_start(&nic);tick(150);
    assert(game_live() && ip4_addr4(&game_ip)==98 && ip4_addr4(netif_ip4_addr(&nic))==41);
#else
    assert(dhcp_start(&nic)==ERR_OK);
    lan=(lan_settings){LAN_STATIC,{192,0,2,98},{255,255,255,0},{192,0,2,1}};
    lan_start(&nic);
    netif_set_link_up(&nic);
    assert(ip4_addr_isany(netif_ip4_addr(&nic)));
    struct etharp_hdr h={0};
    memcpy(&h.sipaddr,lan.ip,4);
    h.shwaddr.addr[0]=4;
    acd_arp_reply(&nic,&h);
    assert(ip_conflict);
    tick(290);
    assert(ip_conflict && ip4_addr_isany(netif_ip4_addr(&nic)));
    tick(160);
    assert(!ip_conflict && netif_ip4_addr(&nic)->addr==lan_ip(lan.ip).addr);
    assert(netif_ip4_gw(&nic)->addr==lan_ip(lan.gateway).addr);
    assert(netif_ip4_netmask(&nic)->addr==lan_ip(lan.mask).addr);
    netif_set_link_down(&nic);
    netif_set_link_up(&nic);
    assert(ip4_addr_isany(netif_ip4_addr(&nic)));
    tick(150);
    assert(netif_ip4_addr(&nic)->addr==lan_ip(lan.ip).addr);
#endif
}
static unsigned adds;
static int scenario;
static err_t respond(void *arg,struct tcp_pcb *pcb,struct pbuf *p,err_t e){
    assert(p && p->tot_len<1800);
    char req[1800],body[700],reply[900];
    req[pbuf_copy_partial(p,req,p->tot_len,0)]=0;
    tcp_recved(pcb,p->tot_len);pbuf_free(p);
    int status=200;
    if(!strncmp(req,"GET /router ",12)){
        strcpy(body,"<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:2</serviceType>"
                    "<controlURL>/ctl</controlURL></service>");
    }else{
        if(scenario==6){
            assert(strstr(req,"<NewExternalPort>3512</NewExternalPort>"));
            assert(strstr(req,ig_protocol));
            assert(strstr(req,"<NewProtocol>TCP") || strstr(req,"<NewProtocol>UDP"));
            if(strstr(req,"#AddPortMapping")){
                assert(strstr(req,"<NewInternalPort>3512</NewInternalPort>"));
                adds++;
                strcpy(body,"<u:AddPortMappingResponse/>");
            }else if(ig.phase==IG_CHECK && !ig.ours){
                status=500;
                strcpy(body,"<UPnPError><errorCode>714</errorCode></UPnPError>");
            }else snprintf(body,sizeof body,"<u:GetSpecificPortMappingEntryResponse>"
                "<NewInternalClient>192.0.2.98</NewInternalClient><NewInternalPort>3512</NewInternalPort>"
                "<NewEnabled>1</NewEnabled><NewPortMappingDescription>%s</NewPortMappingDescription>"
                "<NewLeaseDuration>600</NewLeaseDuration></u:GetSpecificPortMappingEntryResponse>",ig.owner);
        }else{
        assert(!strncmp(req,"POST /ctl ",10) && strstr(req,"<NewExternalPort>7980</NewExternalPort>")
               && strstr(req,"<NewProtocol>UDP</NewProtocol>"));
        if(strstr(req,"#AddPortMapping")){
            assert(strstr(req,"<NewInternalClient>192.0.2.98</NewInternalClient>"));
            assert(strstr(req,"<NewLeaseDuration>600</NewLeaseDuration>"));
            adds++;
            strcpy(body,"<u:AddPortMappingResponse/>");
        }else if((!scenario && !adds) || scenario>=3){
            status=500;
            snprintf(body,sizeof(body),"<UPnPError><errorCode>%d</errorCode>%s",
                     scenario==3?718:714,scenario==4?"":"</UPnPError>");
        }else{
            snprintf(body,sizeof(body),"<u:GetSpecificPortMappingEntryResponse>"
                "<NewInternalClient>192.0.2.%d</NewInternalClient><NewInternalPort>7980</NewInternalPort>"
                "<NewEnabled>1</NewEnabled><NewPortMappingDescription>%s</NewPortMappingDescription>"
                "<NewLeaseDuration>600</NewLeaseDuration></u:GetSpecificPortMappingEntryResponse>",
                scenario==1?99:98,scenario?"manual":ig.owner);
        }
    }
    }
    int len=snprintf(reply,sizeof(reply),"HTTP/1.0 %d reply\r\n\r\n%s",status,body);
    assert(tcp_write(pcb,reply,len,TCP_WRITE_FLAG_COPY)==ERR_OK);
    tcp_recv(pcb,NULL);
    return tcp_close(pcb);
}
static err_t accept_router(void *arg,struct tcp_pcb *pcb,err_t err){
    tcp_recv(pcb,respond);return ERR_OK;
}
static void pump(void){
    for(int i=0;i<30;i++){tick(1);ig_poll(&nic,true);}
}
int main(void){
    lwip_init();
    assert(netif_add(&nic,NULL,NULL,NULL,NULL,setup,ethernet_input));
    netif_set_default(&nic);netif_set_up(&nic);
    check_static();
    ip_addr_t gw;
    IP4_ADDR(&gw,127,0,0,1);
    netif_set_gw(&nic,&gw);
    struct tcp_pcb *srv=tcp_new();
    assert(tcp_bind(srv,&gw,8000)==ERR_OK);
    srv=tcp_listen(srv);tcp_accept(srv,accept_router);
    enum igd_phase expected[]={IG_MAPPED,IG_CONFLICT,IG_EXISTING,IG_CONFLICT,IG_MANUAL};
    for(scenario=0;scenario<5;scenario++){
        adds=0;
        ig_poll(&nic,true);
        assert(ig.phase==IG_DISCOVER && !ig_url("http://127.0.0.10/other"));
        char response[]="HTTP/1.1 200 OK\r\nLOCATION: http://127.0.0.1:8000/router\r\n\r\n";
        struct pbuf *p=pbuf_alloc(PBUF_RAW,strlen(response),PBUF_RAM);
        pbuf_take(p,response,strlen(response));
        ig_discovered(NULL,ig.udp,p,&gw,1900);
        pump();
        assert(ig.phase==expected[scenario] && adds==(!scenario));
        if(!scenario){
            tick(3000);pump();
            assert(ig.phase==IG_MAPPED && adds==2);
        }
        ig_poll(&nic,false);
        assert(ig.phase==IG_IDLE && !ig.tcp && !ig.udp);
        tick(1300);
    }
    ig_poll(&nic,true);tick(50);ig_poll(&nic,true);
    assert(ig.phase==IG_MANUAL);
#ifdef M2W_SPLIT
    ig_poll(&nic,false);tick(1300);
    scenario=6;adds=0;
    build_report.disc="7564f810218b1eaf";build_report.name="Next Tetris";
    plan_poll(&nic,7,true);
    assert(plan.count==2 && ig.phase==IG_DISCOVER);
    char location[]="HTTP/1.1 200 OK\r\nLOCATION: http://127.0.0.1:8000/router\r\n\r\n";
    struct pbuf *q=pbuf_alloc(PBUF_RAW,strlen(location),PBUF_RAM);
    pbuf_take(q,location,strlen(location));ig_discovered(NULL,ig.udp,q,&gw,1900);
    for(int j=0;j<75;j++){tick(1);plan_poll(&nic,7,true);}
    assert(adds==2 && plan.leases[0].ours && plan.leases[1].ours);
    tick(3000);for(int j=0;j<75;j++){tick(1);plan_poll(&nic,7,true);}
    assert(adds==4);
    plan_poll(&nic,0,true);
    assert(!plan.count && !ig.tcp && !ig.udp);
    build_report.disc="759aee7c30a7bbe9";build_report.name="StarLancer";
    plan_poll(&nic,8,false);assert(!plan.count);
    plan_poll(&nic,9,true);assert(plan.count==2 && plan.directplay);
    observe_port(2301,17);observe_port(2301,17);observe_port(2401,6);observe_port(2400,6);
    assert(plan.count==4 && plan.leases[3].port==2400);
    plan_poll(&nic,0,true);
    build_report.disc="df595930565f664e";plan_poll(&nic,10,false);
    assert(!plan.count && wan.pcb);
    uint8_t ans[50];memcpy(ans,wan.query,34);ans[2]=0x81;ans[7]=1;
    memcpy(ans+34,"\xc0\x0c\0\1\0\1\0\0\0\0\0\4\xc0\0\2\1",16);
    ip_addr_t ns;IP4_ADDR(&ns,208,67,222,222);
    for(int j=0;j<2;j++){
        q=pbuf_alloc(PBUF_RAW,50,PBUF_RAM);pbuf_take(q,ans,50);
        wan_reply(NULL,wan.pcb,q,j?&ns:&gw,53);assert(fixes.wan==j);
    }
    plan_poll(&nic,0,true);assert(!daytona_wan.addr && !wan.pcb);
    puts("Two-protocol lease renewals, session switch, DirectPlay and WAN lookup passed");
#endif
    puts("Static ARP conflict, reconnect, IGD mapping, renewal, conflicts and fallback passed");
}
