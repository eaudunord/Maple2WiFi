// Connection state and byte counts come from core 0, never from game data.
#pragma once
static void panel_poll(uint32_t now,int status,unsigned id){
    static uint32_t rendered,flushed;
    if(!panel_addr)return;
    if(now-rendered>=250000u){
        rendered=now;
        const char *state="JOINING WI-FI",*detail="PLEASE WAIT";
        const char *ip=NULL;
        char address[16];
#ifndef MAPLE_DIRECT
        char destination[20]="PI ";
#endif
        if(status==CYW43_LINK_UP){
            ip=ip4addr_ntoa_r(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA]),
                              address,sizeof(address));
            state="WI-FI READY";detail="WAITING FOR GAME";
#ifdef MAPLE_DIRECT
            if(lan.mode==LAN_STATIC)state="STATIC IP READY";
            if(lan.mode==LAN_UPNP)state="DHCP - UPNP ENABLED";
            if(id && active==id){
                if(network_up){
                    state="PPP CONNECTED";
                    detail=afo_active?(afo_replied?"AFO REPLY - UDP 7980":"AFO TCP - UDP 7980"):
                                      "DIRECT LINK READY";
                    if(afo_active && lan.mode==LAN_UPNP){
                        if(afo_replied)state="PPP UP - AFO REPLY";
                        detail=igd_status();
                    }
                }else if(carrier_lost){
                    state="NO CARRIER";detail="HANG UP AND REDIAL";
                }else if(peer){
                    state="NEGOTIATING PPP";detail="WAITING FOR IPCP";
                }else if(dialing){
                    state="DIALING";detail="STARTING PPP";
                }else{
                    state="MAPLE CONNECTED";detail="WAITING FOR DIAL";
                }
            }
#else
            if(id){
                state=connected?"DREAMPI CONNECTED":(client?"CONNECTING TO PI":"RETRYING DREAMPI");
                memcpy(destination+3,(const char *)config.ip,16);
                destination[18]=0;
                detail=destination;
            }else if(bridge_lost){
                state="DREAMPI LOST";detail="HANG UP AND REDIAL";
            }
#endif
        }else if(status==CYW43_LINK_NOIP){
            state="WI-FI CONNECTED";detail="WAITING FOR DHCP";
#ifdef MAPLE_DIRECT
            if(lan.mode==LAN_STATIC){
                state=ip_conflict?"IP CONFLICT":"CHECKING STATIC IP";
                detail=ip_conflict?"RETRY IN 30 SECONDS":"ARP PROBE";
            }
#endif
        }else if(status==CYW43_LINK_BADAUTH){
            state="WI-FI AUTH FAILED";detail="CHECK PASSWORD";
        }else if(status==CYW43_LINK_NONET){
            state="NETWORK NOT FOUND";detail="CHECK 2.4 GHZ WI-FI";
        }else if(status==CYW43_LINK_FAIL){
            state="WI-FI FAILED";detail="RETRYING";
        }
        bool count=id && id==active && ip;
        draw_status(ip,state,detail,count?up.tail-tx_base:0,count?down.head-rx_base:0);
    }
    // One bounded transfer pair per millisecond. No traffic for unchanged tiles.
    if(pending && now-flushed>=1000u){
        flushed=now;
        panel_flush();
    }
}
