#pragma once
// Shared setup state transitions, with hardware operations supplied by web_setup.h.
static unsigned web_session(struct netif *normal,int mode){
    struct netif *sta=&cyw43_state.netif[CYW43_ITF_STA];
    struct netif *n=normal;
    web->net=n;web->ethernet=WEB_WIRED;
    web->next=settings;web->slot=networks.selected;
    if(mode==WEB_RECOVER){
        if(WEB_WIRED){
            panel_message("USB ETHERNET","REQUESTING DHCP");
            web->changed=1;web_dhcp_mode(n);
            mode=web_ready(n,12000)?WEB_LAN:WEB_AP;
        }else mode=WEB_AP;
    }
    if(mode==WEB_LAN && !WEB_WIRED && !settings.secret.ssid[0])mode=WEB_AP;
    if(mode==WEB_LAN && !web_cancel()){
        panel_message("LAN SETUP","WAITING FOR NETWORK");
        if(!WEB_WIRED && !netif_is_link_up(n))
            cyw43_arch_wifi_connect_async(settings.secret.ssid,settings.secret.pass,CYW43_AUTH_WPA2_AES_PSK);
        if(!web_ready(n,16000))mode=WEB_AP;
    }
    if(web_cancel())return WEB_STOP;
    if(mode==WEB_AP){
        web->changed=web->radio=1;
        web_detach_static(normal);
        dhcp_release_and_stop(normal);
        if(!WEB_WIRED)cyw43_arch_disable_sta_mode();
        web->ethernet=0;
    }
    unsigned action;
    if(mode==WEB_AP)action=web_start_ap();
    else{
        format_mac(n->hwaddr);
        memcpy(web->lease,netif_ip4_addr(n),4);
        memcpy(web->next.mask,netif_ip4_netmask(n),4);
        memcpy(web->next.gw,netif_ip4_gw(n),4);
        action=web_serve(WEB_LAN,NULL,NULL);
    }
    if(web_cancel())return WEB_STOP;
    if(action==WEB_JOIN){
        if(mode!=WEB_AP){
            web->changed=web->radio=1;
            web_detach_static(n);
            dhcp_release_and_stop(n);
            cyw43_arch_disable_sta_mode();
        }
        panel_message("TESTING WI-FI","REQUESTING DHCP");
        cyw43_arch_enable_sta_mode();
        web->net=n=sta;netif_set_default(n);
        if(cyw43_arch_wifi_connect_async(web->next.secret.ssid,web->next.secret.pass,CYW43_AUTH_WPA2_AES_PSK)
           || !web_ready(n,35000))return WEB_STOP;
        memcpy(web->lease,netif_ip4_addr(n),4);
        memcpy(web->next.mask,netif_ip4_netmask(n),4);
        memcpy(web->next.gw,netif_ip4_gw(n),4);
        action=WEB_SAVE;
    }
    if(web_cancel())return WEB_STOP;
    if(action==WEB_SAVE && web->next.lan==1){
        if(!web_candidate(web->next.ip,web->lease,web->next.mask,web->next.gw))return WEB_STOP;
        panel_message("TESTING STATIC IP","CHECKING GATEWAY");
        web->changed=1;web_detach_static(n);
        if(!web_static() || web_cancel())return WEB_STOP;
    }
#ifdef M2W_SPLIT
    if(action==WEB_SAVE && (!netif_is_link_up(n) || memcmp(netif_ip4_addr(n),web->lease,4) ||
       (web->next.lan==1 && (!game_live() || memcmp(&game_ip,web->next.ip,4)))))return WEB_STOP;
#else
    if(action==WEB_SAVE && (!netif_is_link_up(n) || ip_conflict ||
       memcmp(netif_ip4_addr(n),web->next.lan==1?web->next.ip:web->lease,4)))return WEB_STOP;
#endif
    return action;
}
static void setup_run(struct netif *normal,int mode){
    if(!panel_addr || loader_seen)return;
    const lan_settings original=lan;
    while(!loader_seen){
        recovery=0;
        web=calloc(1,sizeof *web);
        if(!web)return;
        unsigned action=web_session(normal,mode);
        if(!web_cancel() && (action==WEB_SAVE || action==WEB_SERVICES)){
            panel_message("SAVING CONFIG","DO NOT POWER OFF");
            if(!loader_seen){
                const char *err=action==WEB_SERVICES?upload_commit():web_persist();
                panel_message(err?err:"SETTINGS SAVED","RESTARTING");
                watchdog_reboot(0,0,2000);
                for(;;)sleep_ms(1000);
            }
        }
        // A loader request cancels all uncommitted changes without rebooting.
        struct netif *sta=&cyw43_state.netif[CYW43_ITF_STA];
        int sta_on=cyw43_state.itf_state&(1<<CYW43_ITF_STA);
        if(web->changed){
            web_detach_static(web->net==sta?sta:normal);
            if(sta_on && web->radio){
                dhcp_release_and_stop(sta);cyw43_arch_disable_sta_mode();sta_on=0;
            }
            if(!WEB_WIRED && !sta_on)cyw43_arch_enable_sta_mode();
            netif_set_default(normal);
            lan=original;
#ifdef M2W_SPLIT
            lan_start(normal);
            if(!dhcp_supplied_address(normal))dhcp_start(normal);
#else
            if(lan.mode==LAN_STATIC)lan_start(normal);
            else if(!dhcp_supplied_address(normal))dhcp_start(normal);
#endif
            if(!WEB_WIRED && settings.secret.ssid[0] && !netif_is_link_up(normal))
                cyw43_arch_wifi_connect_async(settings.secret.ssid,settings.secret.pass,CYW43_AUTH_WPA2_AES_PSK);
        }
        format_mac(normal->hwaddr);
        upload_reset();
        mbedtls_platform_zeroize(web,sizeof *web);free(web);web=NULL;
        if(loader_seen || (!recovery && action!=WEB_FORCE_AP))break;
        mode=recovery?WEB_RECOVER:WEB_AP;
    }
    panel_message(loader_seen?"LOADER ACTIVE":"SETUP CLOSED",loader_seen?"RESUMING":"SETTINGS NOT SAVED");
}
static void setup_initial(struct netif *n){
    if(ota.trial || loader_seen || (watchdog_hw->ctrl&WATCHDOG_CTRL_ENABLE_BITS))return;
    if(setup_flag)setup_run(n,setup_flag);
    else if(setup_blank || (!WEB_WIRED && !settings.secret.ssid[0]))setup_run(n,WEB_RECOVER);
}
static void setup_idle(struct netif *n){
    int event=setup_button();
    if(event)setup_run(n,event==10?WEB_RECOVER:WEB_LAN);
}
