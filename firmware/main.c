#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/cyw43_arch.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "lwip/tcp.h"
#include "maple.pio.h"
#include "link.h"

static const volatile struct {
    char marker[16],ssid[33],password[65],ip[16];
} config={
#ifdef MAPLE_DIRECT
    "MAPLE-DIRECT-01",
#else
    "MAPLE-NET-CFG01",
#endif
    "","",""};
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
static void __not_in_flash_func(send_frame)(unsigned n){
    uint8_t crc=0;
    for(unsigned i=0;i<n;i++)crc^=reply[i];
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
        uint32_t *p=wave[i==n?crc:reply[i]];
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
        if(n!=want || crc || frame[1]!=0xc0 || frame[2]!=0xe0 || frame[3]!=0x80)continue;
        unsigned len=exchange_frame(frame,n-1,start);
        if(!len)continue;
        while(time_us_32()-start<40)tight_loop_contents();
        if(((gpio_get_all()>>base)&3)==3)send_frame(len);
    }
}

#ifdef MAPLE_DIRECT
#include "direct.h"
#include "lan.h"
#include "upnp.h"
#else
#include "bridge.h"
#endif

#include "display.h"
#include "status.h"

// Keep polling lwIP during association so timeouts, teardown and pending
// Maple OPENs continue to make progress even with an unreachable AP.
static bool wifi_ready(uint32_t now,int status){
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
        cyw43_arch_wifi_connect_async((const char*)config.ssid,(const char*)config.password,
                                      CYW43_AUTH_WPA2_AES_PSK);
    }
    return false;
}

int main(void){
    pio_sm_claim(BUS,0);pio_sm_claim(BUS,1);multicore_launch_core1(bus_loop);
    panel_start();
    if(cyw43_arch_init()){panel_message("WI-FI INIT FAILED","RESTART ADAPTER");return 1;}
    cyw43_arch_enable_sta_mode();
    ip_addr_t ip;
    if(!config.ssid[0] || !ipaddr_aton((const char*)config.ip,&ip)){
        panel_message("SETUP NEEDED","FLASH PRIVATE UF2");
        return 2;
    }
#ifdef MAPLE_DIRECT
    struct netif *sta=&cyw43_state.netif[CYW43_ITF_STA];
    lan=lan_config.settings;
    lan_start(sta);
    resolver=ip;
    afo_init();
#endif
    int prev=-1;
    for(;;){
        cyw43_arch_poll();
        uint32_t now=time_us_32();
#ifdef MAPLE_DIRECT
        lan_poll(sta);
#endif
        int status=cyw43_tcpip_link_status(&cyw43_state,CYW43_ITF_STA);
        bool wifi=wifi_ready(now,status);
        unsigned id=requested_session(now);
#ifdef MAPLE_DIRECT
        if(!wifi && active)disconnect_session(active);
        direct_poll(wifi?id:0,now);
        if(lan.mode==LAN_UPNP)ig_poll(sta,wifi && id && id==active && network_up && afo_active);
        int led=wifi && (network_up || ((now>>(active?17:19))&1));
#else
        bridge_poll(wifi,id,now,&ip);
        int led=wifi && (connected || ((now>>19)&1));
#endif
        panel_poll(now,status,id);
        if(prev!=led){cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN,led);prev=led;}
    }
}
