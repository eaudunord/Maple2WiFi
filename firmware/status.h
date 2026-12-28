// Connection state and byte counts come from core 0, never from game data.
#pragma once
#ifdef MAPLE_DIRECT
#include <stdio.h>
// Count serial bytes at the Maple side of both rings, including PPP framing.
// The panel samples only on core 0 and never waits for the bus handler.
static unsigned tenths_kbps(uint32_t bytes,uint32_t us){
    uint64_t rate=((uint64_t)bytes*80000u+us/2)/us;
    return rate>9999?9999:(unsigned)rate;
}
static void panel_rates(uint32_t now,unsigned token,char text[22]){
    static uint32_t stamp,prev_tx,prev_rx;
    static unsigned session_id,tx,rx;
    uint32_t sent=up.head,received=down.tail,elapsed=now-stamp;
    if(!token || session_id!=token || elapsed>=1000000u){
        if(!token || session_id!=token)tx=rx=0;
        else{
            tx=tenths_kbps(sent-prev_tx,elapsed);
            rx=tenths_kbps(received-prev_rx,elapsed);
        }
        session_id=token;stamp=now;prev_tx=sent;prev_rx=received;
    }
    if(token)snprintf(text,22,"TX%3u.%u RX%3u.%u KBPS",tx/10%1000,tx%10,rx/10%1000,rx%10);
}
#endif
#ifdef M2W_SD_CONFIG
static unsigned setup_seconds;
#endif
static void panel_poll(uint32_t now,int status,unsigned id){
    static uint32_t rendered,flushed;
    if(!panel_addr)return;
    if(now-rendered>=250000u){
        rendered=now;
        const char *state="JOINING WI-FI",*detail="PLEASE WAIT";
        const char *ip=NULL;
        char address[16];
#ifdef M2W_SPLIT
        char dc_address[22]="DC ";
#endif
#ifdef MAPLE_DIRECT
        char rates[22]={0};
        panel_rates(now,status==CYW43_LINK_UP && id==active && network_up?id:0,rates);
#else
        char destination[20]="PI ";
#endif
#ifdef M2W_USB_ETH
        if(wired){
            state=ax.failed || ax.removed?"USB DISCONNECTED":"ETHERNET LINK DOWN";
            detail=ax.failed || ax.removed?"RESTART ADAPTER":"CHECK CABLE";
        }
#endif
        if(status==CYW43_LINK_UP){
#ifdef M2W_USB_ETH
            ip=ip4addr_ntoa_r(netif_ip4_addr(netif_default),address,sizeof(address));
#else
            ip=ip4addr_ntoa_r(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA]),address,sizeof(address));
#endif
            state="WI-FI READY";detail="WAITING FOR GAME";
#ifdef M2W_USB_ETH
            if(wired)state="ETHERNET READY";
#endif
#ifdef MAPLE_DIRECT
            if(lan.mode==LAN_STATIC)state="STATIC IP READY";
            if(lan.mode==LAN_UPNP)state="DHCP - UPNP ENABLED";
#ifdef M2W_VPN
            if(profile_count){
            state=vpn.ready?"VPN READY":vpn.waiting?"VPN RETRY":vpn.resolving?"VPN DNS":"VPN CONNECTING";
            detail=vpn.ready?vpn.display:"WAIT BEFORE DIALING";
            }
            if(id && active==id && (!profile_count || vpn.ready || tunnel.state || network_up)){
#else
            if(id && active==id){
#endif
#ifdef M2W_BBA
                if(eth_active){state="MAPLE BBA";detail=rates;}
                else
#endif
                if(tunnel.state){
                    state=tunnel.state==T_DATA?"RAW TCP " MODEM_RATE " BPS":"DIALING RAW TCP";
                    detail=tunnel.state==T_DATA?rates:"SEGA RALLY 2";
                }else if(network_up){
                    state="PPP UP    " MODEM_RATE " BPS";
                    detail=afo_active?(afo_replied?"AFO REPLY - UDP 7980":"AFO TCP - UDP 7980"):
                                      rates;
                    if(afo_active && lan.mode==LAN_UPNP){
                        if(afo_replied)state="AFO REPLY " MODEM_RATE " BPS";
                        detail=igd_status();
                    }
                }else if(carrier_lost){
                    state="NO CARRIER";detail="HANG UP AND REDIAL";
                }else if(peer){
                    state="NEGOTIATING PPP";
                    if(peer->phase==PPP_PHASE_AUTHENTICATE)detail="AUTHENTICATING";
                    else if(peer->phase==PPP_PHASE_NETWORK)detail="WAITING FOR IPCP";
                    else if(peer->phase>=PPP_PHASE_TERMINATE)detail="LINK CLOSING";
                    else detail=negotiation.stream[0].bytes?"WAITING FOR LCP":"WAITING FOR GAME";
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
#ifdef M2W_USB_ETH
            if(wired)state="ETHERNET CONNECTED";
#endif
#ifdef MAPLE_DIRECT
#ifdef M2W_SPLIT
            if(game_collision){state="DHCP CONFLICT";detail="CHANGE PICO LEASE";}
#else
            if(lan.mode==LAN_STATIC){
                state=ip_conflict?"IP CONFLICT":"CHECKING STATIC IP";
                detail=ip_conflict?"RETRY IN 30 SECONDS":"ARP PROBE";
            }
#endif
#endif
        }else if(status==CYW43_LINK_BADAUTH){
            state="WI-FI AUTH FAILED";detail="CHECK PASSWORD";
        }else if(status==CYW43_LINK_NONET){
            state="NETWORK NOT FOUND";detail="CHECK 2.4 GHZ WI-FI";
        }else if(status==CYW43_LINK_FAIL){
            state="WI-FI FAILED";detail="RETRYING";
        }
#ifdef M2W_SD_CONFIG
#ifdef M2W_SPLIT
        if(status==CYW43_LINK_UP){
            if(game_collision){state="DHCP CONFLICT";detail="CHANGE PICO LEASE";}
            else if(ip_conflict){state="DC IP UNAVAILABLE";detail="CHECK LAN SETTINGS";}
            else if(!game_live()){state="CHECKING DC IP";detail="ARP PROBE";}
            else if(!active){
                ip4addr_ntoa_r(&game_ip,dc_address+3,16);detail=dc_address;
                if(lan.mode==LAN_STATIC)state="PICO DHCP READY";
            }
        }
#endif
        if(!loader_seen && setup_seconds){
            state=setup_seconds<3?"HOLD 3S FOR SETUP":"RELEASE FOR SETUP";
            detail="HOLD 10S FOR AUTO";
        }
#endif
        bool count=id && id==active && ip;
        draw_status(ip,state,detail,count?up.tail-tx_base:0,count?down.head-rx_base:0);
#ifdef MAPLE_DIRECT
        if(rates[0] && afo_active){
            memset(screen[6],0,128);
            label(6,1,rates);
        }
#endif
        if(!count && panel_mac[0]){
            memset(screen[7],0,128);
            label(7,1,"MAC ");
            label(7,25,panel_mac);
        }
    }
    // One bounded transfer pair per millisecond. No traffic for unchanged tiles.
    if(pending && now-flushed>=1000u){
        flushed=now;
        panel_flush();
    }
}
