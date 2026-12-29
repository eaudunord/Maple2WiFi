#pragma once
#include "setup_form.h"
#include "setup_dhcp.h"
#include "hardware/watchdog.h"
#include "hardware/gpio.h"
#include "setup_switch.h"
#include "hardware/structs/watchdog.h"
#include "lwip/etharp.h"

static unsigned setup_stamp,web_open;
static int dismissed;
static int setup_busy(void);
#include "setup_pages.h"
#ifdef M2W_DUAL_BOOT
#include "dual_boot.h"
#include "stock_upload.h"
#endif
#include "setup_ui.h"
#include "service_upload.h"
#include "service_copy.h"
#include "feed_setup.h"
static void web_dhcp(void *ctx,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *src,u16_t port){
    unsigned n=p->tot_len;
    if(port==68 && n<=sizeof web->packet){
        pbuf_copy_partial(p,web->packet,n,0);
        int bytes=web_offer(web->packet,n,web->leases);
        if(bytes){
            struct pbuf *out=pbuf_alloc(PBUF_TRANSPORT,bytes,PBUF_RAM);
            if(out){
                pbuf_take(out,web->packet,bytes);
                udp_sendto_if(pcb,out,IP_ADDR_BROADCAST,68,web->net);
                pbuf_free(out);
            }
        }
    }
    pbuf_free(p);
}
static void web_error(void *arg,err_t e){
    mbedtls_platform_zeroize(arg,sizeof(web_client));
}
static err_t web_close(web_client *c,int abort_now){
    struct tcp_pcb *pcb=c->pcb;
    tcp_arg(pcb,NULL);tcp_recv(pcb,NULL);tcp_err(pcb,NULL);
    web_error(c,0);
    if(abort_now || tcp_close(pcb)!=ERR_OK){tcp_abort(pcb);return ERR_ABRT;}
    return ERR_OK;
}
static err_t web_recv(void *arg,struct tcp_pcb *pcb,struct pbuf *p,err_t err){
    web_client *c=arg;
    if(!p)return web_close(c,0);
#ifdef M2W_DUAL_BOOT
    if(c->stock_offset){pbuf_free(p);return web_close(c,1);}
#endif
    unsigned n=p->tot_len;
    if(setup_busy() || err || c->used+n>=sizeof c->data || web->action){
        pbuf_free(p);return web_close(c,1);
    }
    pbuf_copy_partial(p,c->data+c->used,n,0);c->used+=n;
    tcp_recved(pcb,n);pbuf_free(p);
    char *body=NULL;
    int kind=web_request(c->data,c->used,web->host,&body);
    if(!kind && c->used<sizeof c->data-1)return ERR_OK;
    if(kind==1 || kind==5){
        const char *asset=kind==1?setup_html:setup_js;
        if(tcp_write(pcb,asset,strlen(asset),TCP_WRITE_FLAG_COPY)!=ERR_OK)return web_close(c,1);
        tcp_output(pcb);
        return web_close(c,0);
    }
#ifdef M2W_DUAL_BOOT
    if(kind==4){
        c->stock_offset=(unsigned)(body-c->data);
        return ERR_OK;
    }
#endif
    static const char top[]=SETUP_HTTP "Content-Type: text/plain; charset=utf-8\r\n\r\n";
    memcpy(web->page,top,sizeof top);
    char *out=web->page+sizeof top-1;
    size_t cap=sizeof web->page-sizeof top+1;
    web_fields fields;
    unsigned action=0;
    if(kind==2 && web->mode==WEB_AP && !profile_card && !strncmp(body,"svc=",4)){
        int rc=upload_accept(body+4,web->pin);
        if(rc==2)action=WEB_SERVICES;
        if(!rc && ++web->failures>=5)action=WEB_STOP;
        snprintf(out,cap,rc==2?"M2W-STAGED":rc?"M2W-NEXT":"M2W-REJECT");
    }
    else if(kind==2 && web_form(body,&fields))action=web_submit(&fields,out,cap);
    else snprintf(out,cap,"Invalid request.");
    mbedtls_platform_zeroize(&fields,sizeof fields);
    if(tcp_write(pcb,web->page,strlen(web->page),TCP_WRITE_FLAG_COPY)!=ERR_OK)return web_close(c,1);
    web->action=action;
    tcp_output(pcb);
    return web_close(c,0);
}
static err_t web_accept(void *arg,struct tcp_pcb *pcb,err_t e){
    if(!pcb)return ERR_MEM;
    if(!setup_busy() && !e && ip4_addr_netcmp(&pcb->remote_ip,netif_ip4_addr(web->net),netif_ip4_netmask(web->net))){
        for(int i=0;i<3;i++){
            web_client *c=&web->clients[i];
            if(c->pcb)continue;
            c->pcb=pcb;c->opened=sys_now();
            tcp_arg(pcb,c);tcp_err(pcb,web_error);tcp_recv(pcb,web_recv);return ERR_OK;
        }
    }
    tcp_abort(pcb);return ERR_ABRT;
}

#define WEB_TMP "0:/M2W/CONFIG.NEW"
#define WEB_OLD "0:/M2W/CONFIG.BAK"
static int web_missing(const char *path){
    FRESULT r=f_stat(path,NULL);
    return r==FR_NO_FILE || r==FR_NO_PATH;
}

#ifdef M2W_USB_ETH
#define WEB_WIRED wired
#else
#define WEB_WIRED 0
#endif
static int setup_flag,setup_blank;
static setup_hold held;
static uint32_t sample_at;
static int recovery;
static const char *profile_boot(void){
    uint8_t key[32];
    if(!sd_device_key(key))return "KEY SECTOR BUSY";
    int mounted=sd_mount();
    card_present=mounted;
    const char *err=NULL;
    if(mounted){
        profile_card=!web_missing(SD_INI);
        if(!profile_card && (!web_missing(sd_names[0]) || !web_missing(sd_names[1]) ||
            !web_missing(net_paths[0]) || !web_missing(net_paths[1]) ||
            !web_missing(WEB_TMP) || !web_missing(WEB_OLD)))err="CHECK CARD FILES";
        char flag[10]={0};
        if(profile_card && sd_read_file(COPY_FILE,flag,9)>0){
            flag[strcspn(flag,"\r\n")]=0;
            copy_requested=!strcmp(flag,"COPY");
            memset(flag,0,sizeof flag);
        }
        if(!err && sd_read_file("0:/M2W/SETUP.TXT",flag,9)>0){
            flag[strcspn(flag,"\r\n")]=0;
            if(!strcmp(flag,"AP"))setup_flag=WEB_AP;
            if(!strcmp(flag,"LAN"))setup_flag=WEB_LAN;
            if(setup_flag && f_unlink("0:/M2W/SETUP.TXT")!=FR_OK)setup_flag=0;
        }
    }
    int found=err?0:profile_read(key);
    if(!profile_card && !err){
        sd_addr("46.101.91.123",settings.dns);sd_addr("146.185.135.179",settings.afo);
        service_load(&settings,key);
    }
    mbedtls_platform_zeroize(key,sizeof key);
    sd_unmount();
    if(err)return err;
    if(found<0)return "PROFILE READ ERROR";
    if(profile_card){
        err=sd_load();
        if(!err)profile_capture(&networks.slots[networks.selected],&settings);
        return err;
    }
    if(found)profile_apply(&settings,&networks.slots[networks.selected]);
    else {setup_blank=1;profile_card=mounted;}
    return NULL;
}
static int setup_button(void){
    uint32_t now=sys_now();
    if(setup_busy() || now-sample_at<25)return 0;
    sample_at=now;
    bool down=setup_switch_down();
    int event=front_event(&held,now,down,web_open);
    dcnet_holding=held.prompt && held.down;
    dcnet_prompt=held.prompt?(held.down?3-(now-held.since)/1000:5-(now-held.opened)/1000):0;
    setup_seconds=held.down && !held.fired?(now-held.since)/1000:0;
    if(event==BUTTON_DCNET){
        dcnet_enabled=!dcnet_enabled;
        region_reset(dcnet_enabled);
        dbg_event(dcnet_enabled?"ROUTE_DCNET":"ROUTE_NORMAL",IP_ADDR_ANY,0,0,0,0,0);
        return 0;
    }
    if(event==BUTTON_CANCEL){dismissed=1;return 0;}
    // Close a pending offer before entering the blocking setup UI.
    if(event && ota.waiting && !ota.size && ota.index==OTA_CHECK)ota_stop("SETUP");
    return event;
}
static int web_cancel(void){return setup_busy() || recovery || dismissed;}
static void web_wait(unsigned ms){
    uint32_t start=sys_now();
    while(!web_cancel() && sys_now()-start<ms){
        cyw43_arch_poll();
#ifdef M2W_USB_ETH
        if(wired){
            tuh_task_ext(0,false);ax_tick();
            if(ax.link && !ax.failed && !ax.removed)netif_set_link_up(&ax_net);
            else netif_set_link_down(&ax_net);
        }
#endif
        if(setup_button()==10)recovery=1;
        sleep_ms(1);
    }
}
static unsigned web_serve(unsigned mode,const char *ssid,const char *password){
    struct netif *n=web->net;
    if(mode!=WEB_AP && (ip4_addr4(netif_ip4_addr(n))==98 ||
       (lan.mode==LAN_STATIC && !memcmp(netif_ip4_addr(n),lan.ip,4))))return WEB_STOP;
    web->mode=mode;web->action=0;web->token[0]=0;
#ifdef M2W_DUAL_BOOT
    web->capable=1;web->installed=dual_stock_ok();web->dual=dual_enabled();
#endif
    snprintf(web->pin,sizeof web->pin,"%04u",(unsigned)(get_rand_64()%10000));
    ip4addr_ntoa_r(netif_ip4_addr(n),web->host,sizeof web->host);
    struct tcp_pcb *pcb=tcp_new();
    if(!pcb)return WEB_STOP;
    ip_set_option(pcb,SOF_REUSEADDR);
    tcp_bind_netif(pcb,n);
    if(tcp_bind(pcb,netif_ip_addr4(n),80)!=ERR_OK || !(web->listen=tcp_listen(pcb))){
        tcp_close(pcb);return WEB_STOP;
    }
    tcp_accept(web->listen,web_accept);
    if(ssid){
        memset(screen,0,sizeof screen);
        panel_center(0,"JOIN WI-FI");panel_center(1,ssid);
        label(2,1,"KEY");label(2,27,password);
        panel_center(4,web->host);label(6,1,"PIN");label(6,33,web->pin);
        panel_center(7,"TAP TO EXIT");pending=true;
    }else{
        char note[22];
        snprintf(note,sizeof note,"WEB SETUP   PIN %.4s",web->pin);
        panel_progress(web->host,note,"5 MIN  -  TAP TO EXIT");
    }
    while(panel_flush()){}
    uint32_t start=sys_now();
    while(!web_cancel() && web_active(web->action,sys_now()-start)){
        web_wait(2);
        if(gh.job)feed_poll(mode==WEB_LAN && !web_cancel());
        if(local_probe==1){
            if(sys_now()-probe_start>5000)ota_stop("NO OFFER");
            else ota_poll(n,1);
        }
        if(mode!=WEB_AP && (!netif_is_link_up(n) ||
           memcmp(netif_ip4_addr(n),web->lease,4))){
            web->action=WEB_STOP;break;
        }
        for(int i=0;i<3;i++){
            web_client *c=&web->clients[i];
            if(c->pcb && sys_now()-c->opened>8000u){web_close(c,1);continue;}
#ifdef M2W_DUAL_BOOT
            if(c->pcb && c->stock_offset && !web->action && !web_cancel() &&
               web_active(0,sys_now()-start)){
                const char *status=stock_receive((uint8_t*)c->data+c->stock_offset,
                    c->used-c->stock_offset,web->token,&web->failures);
                if(!strcmp(status,"DONE") || !strcmp(status,"CURRENT"))web->installed=1;
                else if(!strcmp(status,"FLASH"))web->installed=0;
                if(web->failures>=5)web->action=WEB_STOP;
                int bytes=snprintf(web->page,sizeof web->page,"HTTP/1.1 200 OK\r\nConnection: close\r\n"
                    "Content-Type: text/plain\r\nCache-Control: no-store\r\n\r\n%s",status);
                int fail=tcp_write(c->pcb,web->page,bytes,TCP_WRITE_FLAG_COPY)!=ERR_OK;
                if(!fail)tcp_output(c->pcb);
                web_close(c,fail);
            }
#endif
        }
    }
#ifdef M2W_DUAL_BOOT
    stock_clear();
    if(gh.job)feed_end("Setup closed");
    if(local_probe==1)ota_stop("SETUP CLOSED");
    if(web->action!=WEB_PAIR_APPLY)local_probe=0;
#endif
    tcp_close(web->listen);
    for(int i=0;i<3;i++)if(web->clients[i].pcb)web_close(&web->clients[i],1);
    if(!web->action)web->action=WEB_STOP;
    web_wait(1200);
    return web_cancel()?WEB_STOP:web->action;
}
static int web_start_ap(void){
    char ssid[16],password[15];
    snprintf(ssid,sizeof ssid,"M2W-%04X",(unsigned)(get_rand_64()&65535));
    for(int i=0;i<14;i++)password[i]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ"[get_rand_64()&31];
    password[14]=0;
    memcpy(upload.pass,password,sizeof password);
    cyw43_arch_enable_ap_mode(ssid,password,CYW43_AUTH_WPA2_AES_PSK);
    struct netif *n=web->net=&cyw43_state.netif[CYW43_ITF_AP];
    ip4_addr_t addr=lan_ip(web_ap_ip),mask;
    IP4_ADDR(&mask,255,255,255,0);
    netif_set_addr(n,&addr,&mask,&addr);
    netif_set_default(n);
    web->udp=udp_new();
    if(!web->udp || udp_bind(web->udp,IP_ADDR_ANY,67)!=ERR_OK){
        if(web->udp)udp_remove(web->udp);
        cyw43_arch_disable_ap_mode();return WEB_STOP;
    }
    udp_bind_netif(web->udp,n);
    ip_set_option(web->udp,SOF_BROADCAST);
    udp_recv(web->udp,web_dhcp,NULL);
    unsigned action=web_serve(WEB_AP,ssid,password);
    udp_remove(web->udp);
    cyw43_arch_disable_ap_mode();
    return action;
}
static int web_static(void){
    struct netif *n=web->net;
    lan.mode=LAN_STATIC;
    memcpy(lan.ip,web->next.ip,4);memcpy(lan.gateway,web->next.gw,4);
    memcpy(lan.mask,web->next.mask,4);
    lan_start(n);
    uint32_t t=sys_now();
    while(!web_cancel() && !ip_conflict && sys_now()-t<12000 && !game_live()){
        lan_poll(n);web_wait(10);
    }
    if(web_cancel() || !game_live())return 0;
    etharp_cleanup_netif(n);
    for(int i=0;i<5;i++){
        struct eth_addr *mac;
        const ip4_addr_t *ip;
        etharp_request(n,netif_ip4_gw(n));
        web_wait(800);
        if(web_cancel() || ip_conflict || !netif_is_link_up(n))return 0;
        if(etharp_find_addr(n,netif_ip4_gw(n),&mac,&ip)>=0)return 1;
    }
    return 0;
}
static const char *web_commit(int blank){
    uint8_t key[32];
    int len=web_ini(sd_text,sizeof sd_text,&web->next);
    if(!len || !sd_mount())return "CHECK SD CARD";
    if(blank){
        FRESULT r=f_mkdir("0:/M2W");
        if((r!=FR_OK && r!=FR_EXIST) || !web_missing(SD_INI) ||
           !web_missing(sd_names[0]) || !web_missing(sd_names[1]))return "CHECK CARD FILES";
    }
    if(!web_missing(WEB_TMP) || !web_missing(WEB_OLD))return "CHECK INI BACKUP";
    if(!sd_write_file(WEB_TMP,sd_text,len,0) ||
       sd_read_file(WEB_TMP,web->page,sizeof web->page)!=len || memcmp(web->page,sd_text,len))
        return "INI WRITE ERROR";
    const char *err=sd_import(key,&web->next,len);
    mbedtls_platform_zeroize(key,sizeof key);
    if(err)return err;
    if(!blank && f_rename(SD_INI,WEB_OLD)!=FR_OK)return "INI BACKUP ERROR";
    if(f_rename(WEB_TMP,SD_INI)!=FR_OK){
        if(!blank)f_rename(WEB_OLD,SD_INI);
        return "INI RENAME ERROR";
    }
    if(!blank && f_unlink(WEB_OLD)!=FR_OK)return "CHECK INI BACKUP";
    return NULL;
}

static const char *web_persist(void){
    uint8_t key[32];
#ifdef M2W_DUAL_BOOT
    if(web->dual && !dual_stock_ok())return "CHECK PICO2MAPLE";
#endif
    if(!sd_device_key(key))return "CHECK DEVICE KEY";
    networks.selected=web->slot;
    profile_capture(&networks.slots[web->slot],&web->next);
    const char *err=NULL;
    if(profile_card){
        err=web_commit(setup_blank);
        if(!err && !profile_write(key))err="PROFILE WRITE ERROR";
        sd_unmount();
        if(!err)err=sd_load();
    }else if(!service_edit(&web->next,key))err="SERVICE WRITE ERROR";
    else if(!profile_write(key))err="FLASH SAVE ERROR";
#ifdef M2W_DUAL_BOOT
    if(!err && !dual_configure(web->dual))err="BOOT SETTING ERROR";
    if(!err){
        feed_record next=feeds;
        next.github=web->github;next.first=web->priority;
        next.automatic=web->autoarm?1:web->next.ota?2:0;
        if(!feed_save(next,NULL))err="SOURCE SAVE ERROR";
    }
#endif
    mbedtls_platform_zeroize(key,sizeof key);
    return err;
}
static void web_detach_static(struct netif *n){
    (void)n;
    game_stop();
    ip_conflict=false;lan.mode=LAN_DHCP;
}
static void web_dhcp_mode(struct netif *n){
    web_detach_static(n);
    dhcp_release_and_stop(n);
    dhcp_start(n);
}
static int web_ready(struct netif *n,unsigned limit){
    uint32_t start=sys_now();
    while(!web_cancel() && sys_now()-start<limit){
        if(netif_is_link_up(n) && !ip4_addr_isany_val(*netif_ip4_addr(n)) &&
           dhcp_supplied_address(n)){
            if(ip4_addr4(netif_ip4_addr(n))!=98 &&
                (lan.mode!=LAN_STATIC || memcmp(netif_ip4_addr(n),lan.ip,4)))return 1;
            dhcp_release_and_stop(n);
            return 0;
        }
        web_wait(10);
    }
    return 0;
}
#include "setup_session.h"
