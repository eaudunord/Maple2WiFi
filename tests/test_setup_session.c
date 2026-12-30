// Setup state machine with fake network interfaces and an injected loader event.
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#define SD_HOST_TEST
#define M2W_SPLIT
static unsigned char game_ip[4]={192,0,2,98};
static int live=1,probes;
static int game_live(void){return live;}
#include "setup_form.h"
static const char panel_mac[]="00:11:22:33:44:55";
static void sd_random(uint8_t *p,unsigned n){memset(p,42,n);}
#include "setup_pages.h"

struct netif {int up;uint8_t ip[4],mask[4],gw[4],hwaddr[6];};
#define netif_is_link_up(n) ((n)->up)
#define netif_ip4_addr(n) ((n)->ip)
#define netif_ip4_netmask(n) ((n)->mask)
#define netif_ip4_gw(n) ((n)->gw)
#define dhcp_supplied_address(n) ((n)->up)
#define CYW43_ITF_STA 0
#define CYW43_AUTH_WPA2_AES_PSK 1
enum {LAN_DHCP,LAN_STATIC,WATCHDOG_CTRL_ENABLE_BITS=1};
static struct {struct netif netif[2];unsigned itf_state;} cyw43_state;
static struct netif ax,*current;
#define WEB_WIRED wired
static int wired,loader_seen,recovery,ip_conflict,setup_blank,setup_flag,panel_addr=1;
static struct {int trial;} ota;
static unsigned setup_stamp,ota_maple_us,web_open,dismissed;
enum {IDLE,REQUESTED,VERIFIED,REJECTED,PKG_REQUEST,PKG_READY};
static unsigned active,desired,update_state,package_state,modem_idle,up;
static unsigned used(const unsigned *p){return *p;}
static struct {int running;} updater;
static int setup_busy(void);
static void loader_request(void){loader_seen=1;desired=1;ota_maple_us++;}
static struct hw {unsigned ctrl;} hw,*watchdog_hw=&hw;
typedef struct {int mode;} lan_settings;
static lan_settings lan;
static sd_settings settings;
static int event,stage,ap_count,listener_count,button_reads,dhcp_fails;
static int setup_button(void){button_reads++;return event;}
static int web_cancel(void){return setup_busy() || recovery || dismissed;}
static void panel_message(const char *a,const char *b){}
static void format_mac(const uint8_t *p){}
static void netif_set_default(struct netif *n){current=n;}
static void dhcp_start(struct netif *n){n->up=1;sd_addr("192.0.2.42",n->ip);sd_addr("192.0.2.1",n->gw);sd_addr("255.255.255.0",n->mask);}
static void dhcp_release_and_stop(struct netif *n){n->up=0;}
static void web_detach_static(struct netif *n){lan.mode=0;}
static void web_dhcp_mode(struct netif *n){lan.mode=0;dhcp_start(n);}
static void lan_start(struct netif *n){dhcp_start(n);}
static void cyw43_arch_disable_sta_mode(void){cyw43_state.itf_state=0;}
static void cyw43_arch_enable_sta_mode(void){cyw43_state.itf_state=1;}
static int cyw43_arch_wifi_connect_async(const char *s,const char *p,int a){
    dhcp_start(cyw43_state.netif);return 0;
}
static int web_ready(struct netif *n,unsigned limit){
    if(stage==1)loader_request();
    return !dhcp_fails;
}
static unsigned web_start_ap(void){
    ap_count++;
    web->net=&cyw43_state.netif[1];
    if(stage==2 || stage==1)loader_request();
    if(stage==3)loader_request();
    return WEB_JOIN;
}
static unsigned web_serve(unsigned mode,const char *s,const char *p){
    web->mode=mode;listener_count++;
    if(stage==6){
        web->next.debug=1;sd_addr("192.0.2.21",web->next.debug_ip);
    }
    if(stage==7)web->next.ip[3]=99;
    if(stage==5){dismissed=1;return WEB_SAVE;}
    if(stage==3){
        loader_request();return WEB_SAVE;
    }
    return WEB_SAVE;
}
static int web_static(void){
    probes++;lan.mode=1;
    if(stage==4)loader_request();
    return 1;
}
static const char *upload_commit(void){abort();}
static void upload_reset(void){}
static const char *web_persist(void){abort();}
static void watchdog_reboot(int a,int b,int c){abort();}
static void sleep_ms(int n){abort();}
#include "setup_session.h"
int main(void){
    settings.lan=1;sd_addr("192.0.2.98",settings.ip);
    for(wired=0;wired<=1;wired++){
        for(int mode=WEB_AP;mode<=WEB_LAN;mode++){
            for(stage=1;stage<=4;stage++){
                if(stage==2 && mode==WEB_LAN)continue;
                desired=loader_seen=0;listener_count=ap_count=0;
                setup_flag=mode;
                strcpy(settings.secret.ssid,"original");
                struct netif *n=wired?&ax:cyw43_state.netif;
                current=n;cyw43_state.itf_state=!wired;lan.mode=1;lan_start(n);
                live=stage!=4;
                setup_initial(n);
                assert(loader_seen && !web && current==n && lan.mode==1 && n->ip[3]==42 && game_ip[3]==98);
                assert(!strcmp(settings.secret.ssid,"original"));
                int count=listener_count;
                setup_initial(n);assert(listener_count==count);
            }
        }
        desired=loader_seen=dismissed=recovery=0;stage=6;live=1;probes=0;
        struct netif *normal=wired?&ax:cyw43_state.netif;
        web_state state={0};web=&state;lan_start(normal);
        assert(web_session(normal,WEB_LAN)==WEB_SAVE && !probes && !state.changed &&
               state.next.debug && state.next.debug_ip[3]==21);
        stage=7;
        assert(web_session(normal,WEB_LAN)==WEB_STOP && probes==1);
        web=NULL;
        desired=loader_seen=0;setup_flag=0;setup_blank=1;stage=3;
        listener_count=ap_count=0;settings.secret.ssid[0]=0;lan.mode=0;
        struct netif *n=wired?&ax:cyw43_state.netif;
        setup_initial(n);
        assert(loader_seen && ap_count==!wired && listener_count==wired);
        desired=loader_seen=0;dhcp_fails=1;stage=2;ap_count=0;event=10;
        setup_idle(n);
        assert(loader_seen && ap_count==1 && button_reads>0);
        dhcp_fails=0;
        // Completed catalog work and prior loader contact cannot lock setup.
        desired=0;update_state=VERIFIED;package_state=PKG_READY;
        strcpy(settings.secret.ssid,"original");stage=5;event=3;
        int before=listener_count;
        setup_idle(n);
        assert(loader_seen && dismissed && !web_open && listener_count==before+1);
        active=1;setup_idle(n);assert(listener_count==before+1);
        desired=active;modem_idle=1;setup_idle(n);assert(listener_count==before+2 && !web);
        up=1;assert(setup_busy());up=0;desired++;assert(setup_busy());
        desired=active=modem_idle=0;setup_idle(n);assert(listener_count==before+3 && !web);
        update_state=IDLE;package_state=0;
    }
    puts("Loader interrupts DHCP, AP, LAN, and static probe without saving or rebooting");
}
