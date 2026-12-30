#pragma once
// A fresh Maple request preempts setup, even during DHCP or an AP session.
// Keep loader_seen for the independent flash and update protections.
static int setup_busy(void){
    unsigned token=desired;
    if(updater.running || update_state==REQUESTED || package_state==PKG_REQUEST)return 1;
    // Empty polls for the same hung-up modem do not start a new call.
    // A changed token or even one new byte immediately preempts setup.
    if(active && active==token && modem_idle)return used(&up)!=0;
    return active || token || (web_open && ota_maple_us!=setup_stamp);
}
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
        // Keep an already verified, unchanged Dreamcast address during LAN edits.
        int reuse=0;
#ifdef M2W_SPLIT
        reuse=!web->changed && mode==WEB_LAN && settings.lan==LAN_STATIC &&
              !memcmp(settings.ip,web->next.ip,4) && game_live() &&
              !memcmp(&game_ip,web->next.ip,4);
#endif
        if(!reuse){
            panel_message("TESTING STATIC IP","CHECKING GATEWAY");
            web->changed=1;web_detach_static(n);
            if(!web_static() || web_cancel())return WEB_STOP;
        }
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
    if(!panel_addr || setup_busy())return;
#ifdef M2W_FEEDS
    if(gh.job)feed_end("Stopped");
    if(fetch.running)rule_finish(3000);
    if(ota.waiting)ota_stop("SETUP");
    memset(fw_choices,0,sizeof fw_choices);memset(ld_choices,0,sizeof ld_choices);
    local_probe=0;ld_ready=0;feed_offer=0;feed_status="Ready to check";
#endif
    setup_stamp=ota_maple_us;web_open=1;dismissed=0;
    const lan_settings original=lan;
    while(!setup_busy()){
        recovery=0;
        web=calloc(1,sizeof *web);
        if(!web)break;
        unsigned action=web_session(normal,mode);
        if(action==WEB_STOP && !web_cancel() && (web->action==WEB_SAVE || web->action==WEB_JOIN)){
            panel_message("NOT SAVED","CHECK NETWORK AND IP");
            sleep_ms(3500);
        }
#ifdef M2W_FEEDS
        if(!web_cancel() && (action==WEB_RESTORE || action==WEB_IMPORT)){
            panel_message("RESTORING SETTINGS","KEEP POWER ON");
            int ok=action==WEB_IMPORT?legacy_import():backup_run(0);
            panel_message(ok?"RESTORE COMPLETE":"RESTORE FAILED","RESTARTING");
            watchdog_reboot(0,0,3000);
            for(;;)sleep_ms(1000);
        }
        if(!web_cancel() && action==WEB_FACTORY){
            panel_message("FACTORY RESET","KEEP POWER ON");
            int ok=feed_reset();
            panel_message(ok?"RESET COMPLETE":"RESET FAILED","RESTARTING");
            watchdog_reboot(0,0,2000);
            for(;;)sleep_ms(1000);
        }
        if(!web_cancel() && action==WEB_PAIR_APPLY && local_probe==2){
            local_probe=3;probe_start=ota.check_at=sys_now();
        }else local_probe=0;
#endif
        if(!web_cancel() && (action==WEB_SAVE || action==WEB_SERVICES)){
            panel_message("SAVING CONFIG","DO NOT POWER OFF");
            if(!setup_busy()){
                const char *err=action==WEB_SERVICES?upload_commit():web_persist();
                char note[22]="RESTARTING";
                if(!err && action==WEB_SAVE && web->next.debug)
                    snprintf(note,sizeof note,"DEBUG " WEB_IP,WEB_OCTETS(web->next.debug_ip));
                panel_message(err?err:"SETTINGS SAVED",note);
                watchdog_reboot(0,0,err?6000:4000);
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
        if(setup_busy() || (!recovery && action!=WEB_FORCE_AP))break;
        mode=WEB_AP;
    }
    web_open=0;
    panel_message("SETUP CLOSED","RESUMING");
}
static void setup_initial(struct netif *n){
    if(ota.trial || setup_busy() || (watchdog_hw->ctrl&WATCHDOG_CTRL_ENABLE_BITS))return;
    if(setup_flag)setup_run(n,setup_flag);
    else if(setup_blank || (!WEB_WIRED && !settings.secret.ssid[0]))setup_run(n,WEB_RECOVER);
}
static void setup_idle(struct netif *n){
    int event=setup_button();
    if(event){
#ifdef RULE_HOST
        if(fetch.running)rule_finish(2000);
#endif
        setup_run(n,event==10?WEB_AP:WEB_LAN);
    }
}
