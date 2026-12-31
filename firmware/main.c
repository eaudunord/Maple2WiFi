#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/cyw43_arch.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "lwip/tcp.h"
#include "maple.pio.h"
#define M2W_DCLOAD
#include "link.h"
#ifdef M2W_PATCH_SERVER
#include "patch_server.h"
#ifdef M2W_UPDATE
static const uint8_t *loader_reply(const uint8_t *,uint8_t *);
#define M2W_LOADER_BUS
#include "catalog_bus.h"
static void cache_victim_init(void);
static atomic_bool loader_seen;
#ifdef M2W_OTA
static atomic_uint ota_maple_us;
#endif
#endif
#endif
#include "monitor.h"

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
static void __attribute__((optimize("O3"))) __not_in_flash_func(send_frame)(const uint8_t *bytes,unsigned n){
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
static void __attribute__((optimize("O3"))) __not_in_flash_func(bus_loop)(void){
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
        if(n==17 && !memcmp(frame+4,"DC01",4)){
            static uint8_t info[24];
            dev_reply(frame,info,start);
            while(time_us_32()-start<40)tight_loop_contents();
            if(((gpio_get_all()>>base)&3)==3)send_frame(info,sizeof info);
            continue;
        }
        ota_maple_us=start;
#endif
        const uint8_t *out=reply;
        unsigned len;
#ifdef M2W_PATCH_SERVER
#ifdef M2W_UPDATE
        if((n==17 || n==53) && (out=catalog_reply(frame,n-1))){
            len=4u+4u*out[0]; // Maple word count, including LD02 full-size replies
        }else
#endif
        if(n==17 && (out=patch_response(frame,n-1))){
            len=sizeof patch_frames[0];
        }else {
            out=reply;
#endif
        if((n==29 || n==97) && monitor_receive(frame,n-1)){
            out=n==97?at_ack:(frame[4]=='P'?ps_ack:monitor_ack);
            len=sizeof monitor_ack;
        }else
        len=exchange_frame(frame,n-1,start);
#ifdef M2W_PATCH_SERVER
        }
#endif
        if(!len)continue;
        if(!atomic_load_explicit(&loader_seen,memory_order_relaxed))loader_seen=true;
        while(time_us_32()-start<40)tight_loop_contents();
        if(((gpio_get_all()>>base)&3)==3)send_frame(out,len);
    }
}

#ifdef M2W_USB_ETH
#include "asix.h"
#endif
#define M2W_DCNET_REGIONS
#define M2W_LOG_SD
#include "direct.h"
#ifdef M2W_UPDATE
#define M2W_FEEDS
#define M2W_PAIR
static bool trial_loader_ready(void);
static int package_lookup(int online,int first);
static const char *disc_label,*disc_provider;
#include "catalog_net.h"
#include "redirect_update.h"
#endif
#include "lan.h"
#include "upnp.h"
#include "wan_lookup.h"
#include "port_plan.h"

#include "display.h"
#include "status.h"
#include "sd_import.h"
#ifdef M2W_OTA
#include "ota.h"
#include "redirect_https.h"
#include "feed_https.h"
static bool trial_loader_ready(void){
    if(feeds.trial==ota.version && feed_paired(&feeds.seen)){
        if(feeds.seen.fw!=pair_contract.release || feeds.seen.minimum_loader!=pair_contract.minimum ||
           !feed_hash(&ld_active,sizeof ld_active,feeds.seen.loader_hash))return false;
    }
    return ld_pair_valid && (!pair_contract.minimum ||
        (ld_available && ld_active.release>=pair_contract.minimum));
}
#endif

// Keep polling lwIP during association so timeouts, teardown and pending
// Maple OPENs continue to make progress even with an unreachable AP.
static bool wifi_ready(uint32_t now,int status){
    if(!settings.secret.ssid[0])return false;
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
        cyw43_arch_wifi_connect_async(settings.secret.ssid,settings.secret.pass,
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
#include "web_setup.h"
#include "sd_log.h"
#ifdef M2W_DUAL_BOOT
#include "dual_boot.h"
#endif
int main(void){
    setup_switch_init();
#ifdef M2W_DUAL_BOOT
    dual_boot();
#endif
    panel_start();
    panel_message("NETWORK PROFILES","READING...");
    const char *err=profile_boot();
    if(err){panel_message("CONFIG ERROR",err);for(;;)sleep_ms(1000);}
    memcpy(update_key,settings.secret.pairing,32);
    patch_enabled=false;
    feed_restore();
    unsigned running_version=little((const uint8_t*)(XIP_BASE+OTA_IMAGE+12));
    if(feed_recover(running_version))panel_message("UPDATE REVERTED","PREVIOUS PAIR");
    link_bulk=feeds.bulk;
    if(!feed_addr || !source_valid(feed_addr))link_bulk=(bulk_config){0};
    log_card=sources.sd_log && card_present;
    ld_restore();
    ld_select_pair(rom_flash_runtime_to_storage_addr(XIP_BASE)-XIP_BASE,
        running_version,pair_contract.minimum,pair_contract.release);
    ota_allowed=false;
    if(patch_enabled)memcpy(&patch_host.addr,settings.patch_ip,4);
#ifdef M2W_VPN
    profile_count=settings.profiles;
#ifdef M2W_PROFILE_HEADER
    use_operator_profiles=!profile_count;
    if(use_operator_profiles)profile_count=LWIP_ARRAYSIZE(vpn_profiles);
#endif
#endif
    repository_paired=sd_paired(&settings.secret);
    if(repository_paired)cache_restore();
    rule_restore();
    if(rule_generation)rule_source="flash";
    panel_message(profile_card?"SD SETTINGS":"PICO SETTINGS","STARTING NETWORK");
    pio_sm_claim(BUS,0);pio_sm_claim(BUS,1);multicore_launch_core1(bus_loop);
    // SD configuration imports are explicit setup actions.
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
    memcpy(&ip.addr,settings.dns,4);
#if defined(M2W_BBA) && defined(M2W_SPLIT)
    bba_force=settings.bba_force;
#endif
    lan.mode=settings.lan;
    memcpy(lan.ip,settings.ip,4);memcpy(lan.mask,settings.mask,4);
    memcpy(lan.gateway,settings.gw,4);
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
    gamespy_enabled=!settings.gamespy_off;
    memcpy(&afo_server.addr,settings.afo,4);
    if(settings.debug)memcpy(&dbg.host.addr,settings.debug_ip,4);
#ifdef M2W_TIMING
    timing_enabled=settings.debug || sources.sd_log;
#endif
#ifdef M2W_OTA
    ota.enabled=ota_setup();
    dbg_event(ota.enabled?"OTA_BOOT":"OTA_DISABLED",&dbg.host,0,0,0,ota.version,ota.trial);
#endif
    setup_initial(sta);
    int prev=-1;
    for(;;){
#ifdef M2W_TIMING
        bool sample=active && timing_enabled;
        uint32_t mark=sample?time_us_32():0;
        bool dc_live=false;
#ifdef MAPLE_DCNOW
        dc_live=dc.pcb!=NULL && !dc.parked;
#endif
#define MEASURE(phase) do { if(sample){uint32_t stop=time_us_32(); \
        service_sample(phase,mark,stop,dc_live);mark=stop;} }while(0)
#else
#define MEASURE(phase) ((void)0)
#endif
        cyw43_arch_poll();
#ifdef M2W_USB_ETH
        if(wired){
            tuh_task_ext(0,false);
            ax_tick();
            if(ax.link && !ax.failed && !ax.removed)netif_set_link_up(sta);
            else netif_set_link_down(sta);
        }
#endif
        MEASURE(S_NET);
        uint32_t now=time_us_32();
        lan_poll(sta);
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
        vpn_poll(sta,wifi && !dcnet_enabled);
        now=time_us_32();
#endif
        dev_publish(wifi && !dcnet_enabled && game_live()?game_ip.addr:0,now);
        MEASURE(S_VPN);
        unsigned id=requested_session(now);
        bool game_online=wifi;
#ifdef M2W_SPLIT
        game_online=wifi && (dcnet_enabled || game_live());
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
        if(dcnet_enabled)region_poll(wifi,modem_idle?0:id,netif_ip4_addr(sta));
        direct_poll(game_online?id:0,now);
        MEASURE(S_GAME);
#ifdef MAPLE_DCNOW
        if(dc_enabled){
            // Use menu and loading time for SNTP. Once a session starts,
            // dc_poll owns the deadline and never retries during gameplay.
            if(!dc.session && (!dc_clock || dc.syncing))
                dc_sync_clock(wifi && !dcnet_enabled);
            // Check session changes immediately, but avoid reading six ring
            // counters on every spin. Ring progress survives between samples.
            static uint32_t dc_sample;
            // Keep the prepared socket across CONNECT, PPP and BBA address
            // selection. Only dc_traffic() permits an actual presence POST.
            unsigned presence=game_online && id==active && id==dc.gate &&
                (waiting_connect || dialing || (peer && !dead && !hanging_up) || network_up)?id:0;
            if(presence!=dc.session || (presence && now-dc_sample>=10000u)){
                dc_sample=now;
                bool queued=flow_count || used(&up) || used(&down)
#if defined(M2W_SPLIT) && defined(M2W_BBA)
                    || bba_held
#endif
#ifdef M2W_VPN
                    || vpn.count || (vpn.busy && !vpn.ready)
#endif
#ifdef M2W_USB_ETH
                    || (wired && ax.queued)
#endif
                    ;
                dc_poll(wifi,presence,up.tail,down.head,queued);
            }
        }
#endif
        MEASURE(S_DC);
        static uint32_t last_plan;
        unsigned live=!dcnet_enabled && game_online && id && id==active && network_up && game_live()?id:0;
        if(live!=plan.session || (live && now-last_plan>=10000u)){
            last_plan=now;
            plan_poll(sta,live,lan.mode==LAN_UPNP);
        }
#ifdef M2W_UPDATE
        update_poll(sta,wifi);
        rules_poll(sta,wifi);
#ifdef M2W_OTA
        if(local_probe==3 && !ota.waiting && sys_now()-probe_start>15000u)ota_stop("OFFER EXPIRED");
        if(!gh.job)ota_poll(sta,wifi);
        if(feeds.trial && !ota.trial && ota.enabled && cache_victim_ready && !ota_busy()){
            feed_record r=feeds;
            r.trial=0;feed_save(r,NULL);
        }
        if(!gh.job && !fetch.running && wifi && !loader_seen && !ota_busy() &&
           !ota.trial && !ota.waiting && !ota.size && !dc.pcb && !dc.syncing &&
           ota.enabled && !ld_restart && cache_victim_ready &&
           (auto_next>=0 || !gh.stamp || sys_now()-gh.stamp>=21600000u)){
            int i=auto_next>=0?auto_next:next_source(0,1);
            if(i>=0){auto_next=-1;selected_source=i;feed_begin(FEED_CHECK,true);}
            else gh.stamp=sys_now();
        }
        if(gh.job)feed_poll(wifi);
        else if(fetch.running || (!loader_seen && !active))rule_https_poll(wifi);
#endif
#endif
        MEASURE(S_AUX);
        if(wifi || log_card)dbg_poll(sta);
        MEASURE(S_LOG);
        int led=wifi && (network_up || tunnel.state==T_DATA || ((now>>(active?17:19))&1));
#ifdef M2W_OTA
        if(!ota.size)
#endif
        panel_poll(time_us_32(),status,id);
        // Waiting for an idle OTA offer is routine. Only an accepted image
        // or trial boot should interrupt a front-button gesture.
        if(!ota.trial && !ota.size && gh.job!=FEED_FW && gh.job!=LD_INSTALL && !setup_busy())setup_idle(sta);
        else if(held.down || held.prompt || held.first){
            held=(setup_hold){0};setup_seconds=dcnet_prompt=0;
            setup_switch_armed=false;
        }
        if(prev!=led){cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN,led);prev=led;}
        MEASURE(S_PANEL);
#undef MEASURE
    }
}
