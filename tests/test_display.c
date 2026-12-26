// Simulated SSD1306. Optional output directory receives raw page buffers.
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include "link.h"
#define DISPLAY_TEST
static uint8_t device,pixels[8][128],x,y;
static unsigned writes;
static void panel_bus_init(void){}
static bool panel_write(uint8_t addr,const uint8_t *data,unsigned n){
    writes++;
    if(addr!=device)return false;
    if(data[0]==0x40){
        assert(n==17 && x<=112 && y<8);
        memcpy(pixels[y]+x,data+1,16);
    }else if(n==7){
        assert(data[1]==0x21 && data[3]==data[2]+15 && data[4]==0x22 && data[5]==data[6]);
        x=data[2];y=data[5];
    }else assert(!data[0] && (n==2 || n==25));
    return true;
}
#include "display.h"
enum {CYW43_ITF_STA=0,CYW43_LINK_UP=3,CYW43_LINK_NOIP=2,CYW43_LINK_BADAUTH=-3,
      CYW43_LINK_NONET=-2,CYW43_LINK_FAIL=-1};
static struct {int netif[1];} cyw43_state;
#define netif_ip4_addr(x) (x)
static char *ip4addr_ntoa_r(int *ip,char *buf,int n){
    snprintf(buf,n,"192.168.100.123");
    return buf;
}
static unsigned active;
#ifdef MAPLE_DIRECT
enum { LAN_DHCP,LAN_STATIC,LAN_UPNP };
static struct {int mode;} lan;
static bool ip_conflict;
static const char *igd_status(void){return "PORT CONFLICT 7980";}
static bool network_up,afo_active,afo_replied,carrier_lost,peer,dialing;
#define MODE "direct"
#else
static bool bridge_lost,connected,client;
static struct {char ip[16];} config={"192.168.100.100"};
#define MODE "bridge"
#endif
#include "status.h"
static const char *dir;
static uint32_t now=0xfffe0000;
static void sample(int status,const char *name){
    for(unsigned i=0;i<350;i++){
        unsigned old=writes;
        panel_poll(now+=1000,status,active);
        assert(writes-old<=2);
    }
    assert(!memcmp(pixels,screen,sizeof(screen)));
    if(dir){
        char path[512];
        snprintf(path,sizeof(path),"%s/%s-%s.raw",dir,MODE,name);
        FILE *f=fopen(path,"wb");
        assert(f && fwrite(pixels,1,sizeof(pixels),f)==sizeof(pixels));
        fclose(f);
    }
}
int main(int argc,char **argv){
    if(argc>1)dir=argv[1];
    panel_start();
    assert(!panel_addr && writes==2);
    panel_poll(0,CYW43_LINK_UP,0);
    assert(writes==2);
    for(device=0x3c;device<=0x3d;device++){
        panel_start();
        assert(panel_addr==device && !memcmp(pixels,screen,sizeof(screen)));
    }
    device=panel_addr;
    sample(CYW43_LINK_BADAUTH,"auth");
    sample(CYW43_LINK_NOIP,"dhcp");
    sample(CYW43_LINK_UP,"idle");
    unsigned old=writes;
    sample(CYW43_LINK_UP,"idle");
    assert(writes==old);
    active=1;
    down.head=150000;up.tail=9485;
#ifdef MAPLE_DIRECT
    peer=true;
    sample(CYW43_LINK_UP,"ppp");
    network_up=true;
    sample(CYW43_LINK_UP,"online");
    afo_active=afo_replied=true;
#else
    client=true;
    sample(CYW43_LINK_UP,"dial");
    connected=true;
#endif
    sample(CYW43_LINK_UP,"active");
    // Confirm exact visible text, including the target Pi address.
#ifdef MAPLE_DIRECT
    draw_status("192.168.100.123","PPP CONNECTED","AFO REPLY - UDP 7980",9485,150000);
#else
    draw_status("192.168.100.123","DREAMPI CONNECTED","PI 192.168.100.100",9485,150000);
#endif
    assert(!memcmp(pixels,screen,sizeof(screen)));
#ifdef MAPLE_DIRECT
    lan.mode=LAN_UPNP;
    sample(CYW43_LINK_UP,"upnp");
    draw_status("192.168.100.123","PPP UP - AFO REPLY","PORT CONFLICT 7980",9485,150000);
    assert(!memcmp(pixels,screen,sizeof(screen)));
    lan.mode=LAN_STATIC;ip_conflict=true;
    sample(CYW43_LINK_NOIP,"conflict");
    draw_status(NULL,"IP CONFLICT","RETRY IN 30 SECONDS",0,0);
    assert(!memcmp(pixels,screen,sizeof(screen)));
#endif
    up.tail=down.head=0xffffffff;
    sample(CYW43_LINK_UP,"large");
    device=0;
    panel_poll(now+500000,CYW43_LINK_NONET,active);
    assert(!panel_addr);
    old=writes;
    panel_poll(now+1000000,CYW43_LINK_UP,active);
    assert(writes==old);
    puts(MODE " display passed");
}
