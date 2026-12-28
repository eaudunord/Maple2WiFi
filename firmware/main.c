#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/cyw43_arch.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "lwip/tcp.h"
#include "maple.pio.h"
#include "link.h"
#ifdef M2W_PATCH_SERVER
#include "patch_server.h"
#ifdef M2W_UPDATE
#include "catalog_bus.h"
static void cache_victim_init(void);
#ifdef M2W_SD_CONFIG
static atomic_bool loader_seen;
#endif
#ifdef M2W_OTA
static atomic_uint ota_maple_us;
#endif
#endif
#endif
#ifdef MAPLE_DIRECT
#include "monitor.h"
#endif

#ifndef M2W_SD_CONFIG
static const volatile struct {
    char marker[16],ssid[33],password[65],ip[16];
} config={
#ifdef MAPLE_DIRECT
    "MAPLE-DIRECT-01",
#else
    "MAPLE-NET-CFG01",
#endif
    "","",""};
#endif
static uint32_t wave[256][2];
static unsigned base,rxpc,txpc;
static uint8_t frame[1030];
#define BUS pio1
static void init_wave(void){
    // 8 MHz, four ticks per bit. A falls on odd bits, B on even bits.
    for(unsigned x=0;x<256;x++){

        for(int i=0;i<4;i++){
            unsigned b=(x>>(7-2*i))&1, c=(x>>(6-2*i))&1;
            unsigned pair=1 | ((1+2*b)<<2) | (2*b<<4) | (2*b<<6)
                         | (2<<8) | ((2+c)<<10) | (c<<12) | (c<<14);
            wave[x][i/2]|=pair<<((i&1)*16);

        }
    }
}
static void __not_in_flash_func(send_frame)(const uint8_t *bytes,unsigned n){
    uint8_t crc=0;
    for(unsigned i=0;i<n;i++)crc^=bytes[i];
    unsigned mask=3u<<base;
    pio_sm_set_enabled(BUS,1,false);
    pio_sm_clear_fifos(BUS,1);
    pio_sm_restart(BUS,1);
    pio_sm_exec(BUS,1,pio_encode_jmp(txpc));
    pio_sm_set_pins_with_mask(BUS,1,mask,mask);
    pio_sm_set_consecutive_pindirs(BUS,1,base,2,true);
    pio_sm_put(BUS,1,0x00aa00aa);
    pio_sm_put(BUS,1,0x00aa00aa);
    pio_sm_put(BUS,1,0xaaaaaaaa);
    pio_sm_set_enabled(BUS,1,true);
    for(unsigned i=0;i<=n;i++){
        uint32_t *p=wave[i==n?crc:bytes[i]];
        pio_sm_put_blocking(BUS,1,i?p[0]:p[0]|2u);
        pio_sm_put_blocking(BUS,1,p[1]);
    }
    pio_sm_put_blocking(BUS,1,0x540157fd);
    pio_sm_put_blocking(BUS,1,0xfffd5401);
    while(!pio_sm_is_tx_fifo_empty(BUS,1)) tight_loop_contents();
    busy_wait_us_32(3);
    pio_sm_set_enabled(BUS,1,false);
    pio_sm_set_consecutive_pindirs(BUS,1,base,2,false);
}
static void __not_in_flash_func(bus_loop)(void){
#ifdef M2W_UPDATE
    cache_victim_init();
#endif
    gpio_init(15);gpio_pull_up(15);sleep_us(20);
    base=gpio_get(15)?16:6;
    init_wave();
    rxpc=pio_add_program(BUS,&maple_rx_program);
    txpc=pio_add_program(BUS,&maple_tx_program);
    for(unsigned i=base;i<base+2;i++){pio_gpio_init(BUS,i);gpio_pull_up(i);}
    pio_sm_config r=maple_rx_program_get_default_config(rxpc);
    sm_config_set_in_pins(&r,base);
    sm_config_set_in_shift(&r,false,true,16);
    sm_config_set_fifo_join(&r,PIO_FIFO_JOIN_RX);
    pio_sm_init(BUS,0,rxpc,&r);
    pio_sm_config t=maple_tx_program_get_default_config(txpc);
    sm_config_set_out_pins(&t,base,2);
    sm_config_set_out_shift(&t,true,true,32);
    sm_config_set_clkdiv(&t,clock_get_hz(clk_sys)/8000000.f);
    sm_config_set_fifo_join(&t,PIO_FIFO_JOIN_TX);
    pio_sm_init(BUS,1,txpc,&t);
    for(;;){
        pio_sm_clear_fifos(BUS,0);pio_sm_restart(BUS,0);
        pio_sm_exec(BUS,0,pio_encode_jmp(rxpc));
        pio_sm_set_enabled(BUS,0,true);
        unsigned n=0,want=5,crc=0;
        uint32_t start=time_us_32();
        while(n<want){
            if(pio_sm_is_rx_fifo_empty(BUS,0)){
                if(time_us_32()-start>(n?14:10000))break;
                continue;
            }
            uint32_t x=pio_sm_get(BUS,0),v=0;
            for(int j=12;j>=0;j-=4)v=(v<<2)|((x>>(j+2))&2)|((x>>j)&1);
            frame[n++]=v; crc^=v;
            if(n==1)want=5+v*4;
            start=time_us_32();
        }
        pio_sm_set_enabled(BUS,0,false);
#ifdef M2W_UPDATE
        observe_bus(frame,n,want,crc);
#endif
        if(n!=want || crc || frame[1]!=0xc0 || frame[2]!=0xe0 || frame[3]!=0x80)continue;
#ifdef M2W_OTA
        ota_maple_us=start;
#endif
        const uint8_t *out=reply;
        unsigned len;
#ifdef M2W_PATCH_SERVER
#ifdef M2W_UPDATE
        if((n==17 || n==53) && (out=catalog_reply(frame,n-1))){
            len=208;
        }else
#endif
        if(n==17 && (out=patch_response(frame,n-1))){
            len=sizeof patch_frames[0];
        }else {
            out=reply;
#endif
#ifdef MAPLE_DIRECT
        if((n==29 || n==97) && monitor_receive(frame,n-1)){
            out=n==97?at_ack:(frame[4]=='P'?ps_ack:monitor_ack);
            len=sizeof monitor_ack;
        }else
#endif
        len=exchange_frame(frame,n-1,start);
#ifdef M2W_PATCH_SERVER
        }
#endif
        if(!len)continue;
#ifdef M2W_SD_CONFIG
        if(!atomic_load_explicit(&loader_seen,memory_order_relaxed))loader_seen=true;
#endif
        while(time_us_32()-start<40)tight_loop_contents();
        if(((gpio_get_all()>>base)&3)==3)send_frame(out,len);
    }
}

#ifdef MAPLE_DIRECT
#ifdef M2W_USB_ETH
#include "asix.h"
#endif
#include "direct.h"
#ifdef M2W_UPDATE
#include "catalog_net.h"
#endif
#include "lan.h"
#include "upnp.h"
#else
#include "bridge.h"
#include "bridge_debug.h"
#endif

#include "display.h"
#include "status.h"
#ifdef M2W_SD_CONFIG
#include "sd_import.h"
#endif
#ifdef M2W_OTA
#include "ota.h"
#endif

// Keep polling lwIP during association so timeouts, teardown and pending
// Maple OPENs continue to make progress even with an unreachable AP.
static bool wifi_ready(uint32_t now,int status){
#ifdef M2W_SD_CONFIG
    if(!settings.secret.ssid[0])return false;
#endif
    static bool joined,joining;
    static uint32_t started;
    if(status==CYW43_LINK_UP){
        if(!joined)cyw43_wifi_pm(&cyw43_state,CYW43_NO_POWERSAVE_MODE);
        joined=true;
        joining=false;
        return true;
    }
    joined=false;
    if(status==CYW43_LINK_NOIP)return false;
    if(!joining || now-started>=12000000u){
        joining=true;
        started=now;
#ifdef M2W_SD_CONFIG
        cyw43_arch_wifi_connect_async(settings.secret.ssid,settings.secret.pass,
#else
        cyw43_arch_wifi_connect_async((const char*)config.ssid,(const char*)config.password,
#endif
                                      CYW43_AUTH_WPA2_AES_PSK);
    }
    return false;
}

#ifdef M2W_USB_ETH
static bool ethernet_boot(void){
    if(!tuh_init(0))return false;
    panel_message("USB ETHERNET","CHECKING ASIX");
    uint32_t start=sys_now();
    while(sys_now()-start<(ax.dev?9000u:1500u) && !ax.failed && !ax.removed && !ax.link){
        tuh_task_ext(0,false);
        cyw43_arch_poll();
        ax_tick();
    }
    if(ax.link && !ax.failed &&
       netif_add(&ax_net,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4,NULL,ax_init_net,ethernet_input)){
        netif_set_default(&ax_net);
        netif_set_up(&ax_net);
        return true;
    }
    tuh_deinit(0);
    if(ax.vid){
        char msg[22];
        snprintf(msg,sizeof msg,"%04X:%04X S%u",ax.vid,ax.pid,ax.step);
        panel_message(ax.failed?"USB ERROR - WI-FI":ax.dev?"NO LINK - WI-FI":"UNKNOWN USB - WI-FI",msg);
        sleep_ms(2500);
    }
    return false;
}
#endif
#ifdef M2W_SD_CONFIG
#include "web_setup.h"
#endif
#ifdef M2W_DUAL_BOOT
#include "dual_boot.h"
#endif
int main(void){
#ifdef M2W_SD_CONFIG
    setup_switch_init();
#ifdef M2W_DUAL_BOOT
    dual_boot();
#endif
    panel_start();
    panel_message("NETWORK PROFILES","READING...");
    const char *err=profile_boot();
    if(err){panel_message("CONFIG ERROR",err);for(;;)sleep_ms(1000);}
    memcpy(update_key,settings.secret.pairing,32);
    patch_enabled=settings.patch;
    ota_allowed=settings.ota;
    if(patch_enabled)memcpy(&patch_host.addr,settings.patch_ip,4);
#ifdef M2W_VPN
    profile_count=settings.profiles;
#endif
    repository_paired=sd_paired(&settings.secret);
    if(repository_paired)cache_restore();
    panel_message(profile_card?"SD SETTINGS":"PICO SETTINGS","STARTING NETWORK");
#elif defined(M2W_UPDATE)
    cache_restore();
#endif
    pio_sm_claim(BUS,0);pio_sm_claim(BUS,1);multicore_launch_core1(bus_loop);
#ifdef M2W_SD_CONFIG
    copy_from_card();
#else
    panel_start();
#endif
    if(cyw43_arch_init()){panel_message("WI-FI INIT FAILED","RESTART ADAPTER");return 1;}
    struct netif *sta=&cyw43_state.netif[CYW43_ITF_STA];
#ifdef M2W_USB_ETH
    wired=ethernet_boot();
    if(wired)sta=&ax_net;
    else
#endif
    cyw43_arch_enable_sta_mode();
    format_mac(sta->hwaddr);
#ifdef MAPLE_DCNOW
    dc_enabled=settings.presence.enabled;
    if(dc_enabled){
        dc_hash(panel_mac,dc.hash);
        strcpy(dc.username,settings.presence.name);
        strcpy(dc.email_hash,settings.presence.email_hash);
    }
#endif
    ip_addr_t ip;
#ifdef M2W_SD_CONFIG
    memcpy(&ip.addr,settings.dns,4);
#if defined(M2W_BBA) && defined(M2W_SPLIT)
    bba_force=settings.bba_force;
#endif
    lan.mode=settings.lan;
    memcpy(lan.ip,settings.ip,4);memcpy(lan.mask,settings.mask,4);
    memcpy(lan.gateway,settings.gw,4);
#else
    if(!config.ssid[0] || !ipaddr_aton((const char*)config.ip,&ip)){
        panel_message("SETUP NEEDED - MAC",panel_mac);
        return 2;
    }
#ifdef MAPLE_DIRECT
    lan=lan_config.settings;
#endif
#endif
#ifdef MAPLE_DIRECT
    lan_start(sta);
#ifdef M2W_USB_ETH
    if(wired &&
#ifndef M2W_SPLIT
       lan.mode!=LAN_STATIC &&
#endif
       dhcp_start(sta)!=ERR_OK){
        panel_message("ETH DHCP FAILED","RESTART ADAPTER");return 3;
    }
#endif
    resolver=ip;
#ifdef M2W_SD_CONFIG
    memcpy(&afo_server.addr,settings.afo,4);
    if(settings.debug)memcpy(&dbg.host.addr,settings.debug_ip,4);
#ifdef M2W_TIMING
    timing_enabled=settings.debug;
#endif
#else
    afo_init();
    dbg_init();
#endif
#ifdef M2W_OTA
    ota.enabled=ota_setup();
    dbg_event(ota.enabled?"OTA_BOOT":"OTA_DISABLED",&dbg.host,0,0,0,ota.version,ota.trial);
#endif
#endif
#ifdef M2W_SD_CONFIG
    setup_initial(sta);
#endif
    int prev=-1;
    for(;;){
        cyw43_arch_poll();
#ifdef M2W_USB_ETH
        if(wired){
            tuh_task_ext(0,false);
            ax_tick();
            if(ax.link && !ax.failed && !ax.removed)netif_set_link_up(sta);
            else netif_set_link_down(sta);
        }
#endif
        uint32_t now=time_us_32();
#ifdef MAPLE_DIRECT
        lan_poll(sta);
#endif
        int status;
        bool wifi;
#ifdef M2W_USB_ETH
        if(wired){
            status=!netif_is_link_up(sta)?CYW43_LINK_DOWN:
                ip4_addr_isany_val(*netif_ip4_addr(sta))?CYW43_LINK_NOIP:CYW43_LINK_UP;
            wifi=status==CYW43_LINK_UP;
        }else
#endif
        {
            status=cyw43_tcpip_link_status(&cyw43_state,CYW43_ITF_STA);
            wifi=wifi_ready(now,status);
        }
#ifdef M2W_SPLIT
        if(game_collision)wifi=false;
#endif
#ifdef M2W_VPN
        vpn_poll(sta,wifi);
        now=time_us_32();
#endif
        unsigned id=requested_session(now);
#ifdef MAPLE_DIRECT
        bool game_online=wifi;
#ifdef M2W_SPLIT
        game_online=wifi && game_live();
#ifdef M2W_BBA
        // A BBA can supply its own static address even if .98 is busy.
        // Keep Maple alive during ACD. game_forward still requires game_live().
        if(wifi && id && id==ethernet_token && game_lan==sta &&
           ip4_addr_cmp(netif_ip4_addr(sta),&game_lease) &&
           ip4_addr_cmp(netif_ip4_netmask(sta),&game_mask) &&
           ip4_addr_cmp(netif_ip4_gw(sta),&game_router))game_online=true;
#endif
#endif
        if(!game_online && active)disconnect_session(active);
        direct_poll(game_online?id:0,now);
#ifdef MAPLE_DCNOW
        dc_poll(wifi,game_online && game_live() && id==active && network_up?id:0);
#endif
        if(lan.mode==LAN_UPNP)ig_poll(sta,game_online && id && id==active && network_up && afo_active
#ifdef M2W_SPLIT
                                          && game_live()
#endif
                                          );
#ifdef M2W_UPDATE
        update_poll(sta,wifi);
#ifdef M2W_OTA
        ota_poll(sta,wifi);
#endif
#endif
        if(wifi)dbg_poll(sta);
        int led=wifi && (network_up || ((now>>(active?17:19))&1));
#else
        bridge_poll(wifi,id,now,&ip);
        if(wifi)bridge_report(sta,now);
        int led=wifi && (connected || ((now>>19)&1));
#endif
#ifdef M2W_OTA
        if(!ota.size)
#endif
        panel_poll(now,status,id);
#ifdef M2W_SD_CONFIG
        if(!loader_seen && !ota.trial && !ota.size && !ota.waiting)setup_idle(sta);
#endif
        if(prev!=led){cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN,led);prev=led;}
    }
}
