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
static unsigned active;
static bool network_up,carrier_lost,dialing,modem_idle;
enum {T_DATA=3};
static struct {unsigned state;bool dcnet;} tunnel;
#define M2W_SD_CONFIG
#define M2W_UPDATE
static bool dcnet_enabled;
static unsigned package_state,package_progress;
enum {PKG_READY=2};
static struct {char name[48];} build_report;
enum {PPP_PHASE_AUTHENTICATE=7,PPP_PHASE_NETWORK=9,PPP_PHASE_TERMINATE=11};
static struct {unsigned phase;} test_peer,*peer;
static struct {struct {unsigned bytes;} stream[2];} negotiation;
#define MODE "direct"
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
    format_mac((uint8_t[]){0,1,0xab,0xcd,0xef,0xff});
    assert(!strcmp(panel_mac,"00:01:AB:CD:EF:FF"));
    active=1;
    screen[0][0]^=1;pending=true;old=writes;
    last_poll=now;
    panel_poll(now+1400,CYW43_LINK_UP,active);assert(writes==old);
    panel_poll(now+16000,CYW43_LINK_UP,active);assert(writes==old);
    panel_poll(now+19999,CYW43_LINK_UP,active);assert(writes==old);
    last_poll=now+20000;
    panel_poll(now+24000,CYW43_LINK_UP,active);assert(writes==old+2);
    now+=24000;
    down.head=150000;up.tail=9485;
    peer=&test_peer;
    sample(CYW43_LINK_UP,"wait");
    negotiation.stream[0].bytes=10;
    sample(CYW43_LINK_UP,"lcp");
    peer->phase=PPP_PHASE_NETWORK;
    sample(CYW43_LINK_UP,"ipcp");
    sample(CYW43_LINK_UP,"ppp");
    network_up=true;
    sample(CYW43_LINK_UP,"online");
    panel_live("DIRECT","MODEM 115200","UP 0.0 DN 0.0 KBPS");
    assert(!memcmp(pixels,screen,sizeof(screen)));
    up.head+=11520;down.tail+=5760;
    strcpy(build_report.name,"PSO Ver.2 PAL - Maple BBA RX2");
    package_state=PKG_READY;package_progress=2;
    for(int i=0;i<3;i++)sample(CYW43_LINK_UP,"rates");
    panel_live("DIRECT","MODEM 115200","UP 92.2 DN 46.1 KBPS");
    memset(screen[2],0,128);memset(screen[3],0,128);panel_headline("PSO VER.2 PAL");
    assert(!memcmp(pixels,screen,sizeof(screen)));
    active=0;network_up=false;dcnet_prompt=5;
    sample(CYW43_LINK_UP,"prompt");
    panel_progress("USE DCNET?","HOLD 3S TO CONFIRM","TAP TO CANCEL    5S");
    assert(!memcmp(pixels,screen,sizeof(screen)));
    dcnet_enabled=true;
    sample(CYW43_LINK_UP,"normal-prompt");
    panel_progress("USE NORMAL ROUTING?","HOLD 3S TO CONFIRM","TAP TO CANCEL    5S");
    assert(!memcmp(pixels,screen,sizeof(screen)));
    dcnet_holding=true;dcnet_prompt=2;
    sample(CYW43_LINK_UP,"normal-hold");
    panel_progress("USE NORMAL ROUTING?","RELEASE TO CANCEL","KEEP HOLDING     2S");
    assert(!memcmp(pixels,screen,sizeof(screen)));
    dcnet_holding=false;
    dcnet_prompt=0;
    sample(CYW43_LINK_UP,"dcnet");
    panel_progress("READY","DCNET ENABLED","HOLD 3S FOR SETUP");
    assert(!memcmp(pixels,screen,sizeof(screen)));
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
