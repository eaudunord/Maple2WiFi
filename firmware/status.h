// Connection state and byte counts come from core 0, never from game data.
#pragma once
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
    if(token){
        if(tx>=1000 || rx>=1000)snprintf(text,22,"UP %u DN %u KBPS",(tx+5)/10%10000,(rx+5)/10%10000);
        else snprintf(text,22,"UP %u.%u DN %u.%u KBPS",tx/10%100,tx%10,rx/10%100,rx%10);
    }
}
#ifdef M2W_SD_CONFIG
static unsigned setup_seconds,dcnet_prompt;
static bool dcnet_holding;
#endif
static void panel_live(const char *route,const char *kind,const char *rates){
    char title[43]="ONLINE";
#ifdef M2W_UPDATE
    if(package_state==PKG_READY && package_progress==2 && build_report.name[0]){
        const char *name=build_report.name;
        unsigned i=0;
        while(i<42 && name[i] && strncmp(name+i," - ",3)){
            char c=name[i];
            title[i++]=c>='a' && c<='z'?c-32:c;
        }
        title[i]=0;
    }
#endif
    panel_header();panel_headline(title);
    label(5,1,route);label(5,128-strlen(kind)*6,kind);
    for(unsigned i=0;i<strlen(route)*6+2;i++)screen[5][i]^=255;
    panel_center(7,rates);
}
static void panel_state(uint32_t now,int status,unsigned id){
    bool connected=status==CYW43_LINK_UP && id && id==active && (!modem_idle || carrier_lost);
    bool live=connected && (network_up || tunnel.state==T_DATA);
    char rates[22]={0};
    panel_rates(now,live?id:0,rates);
#ifdef M2W_SD_CONFIG
    if(dcnet_prompt){
        char hint[]="TAP TO CANCEL    5S";
        if(dcnet_holding)memcpy(hint,"KEEP HOLDING     ",17);
        hint[17]='0'+dcnet_prompt;
        panel_progress(dcnet_enabled?"USE NORMAL ROUTING?":"USE DCNET?",
                       dcnet_holding?"RELEASE TO CANCEL":"HOLD 3S TO CONFIRM",hint);
        return;
    }
    if(setup_seconds){
        panel_progress("WEB SETUP",setup_seconds<3?"HOLD 3S FOR SETUP":"RELEASE FOR SETUP","HOLD 10S FOR AUTO");
        return;
    }
#endif
    if(status!=CYW43_LINK_UP){
        const char *state="JOINING WI-FI",*note="CONNECTING TO ROUTER",*hint="PLEASE WAIT";
        if(status==CYW43_LINK_NOIP){
            state="WI-FI CONNECTED";note="GETTING IP ADDRESS";
#ifdef M2W_USB_ETH
            if(wired)state="ETHERNET CONNECTED";
#endif
#ifdef M2W_SPLIT
            if(game_collision){state="DHCP CONFLICT";note="CHANGE PICO LEASE";hint="HOLD 3S FOR SETUP";}
#endif
        }
#ifdef M2W_USB_ETH
        else if(wired){
            bool lost=ax.failed || ax.removed;
            state=lost?"USB DISCONNECTED":"ETHERNET LINK DOWN";
            note=lost?"RESTART ADAPTER":"CHECK CABLE";hint="";
        }
#endif
        else if(status==CYW43_LINK_BADAUTH){state="WI-FI AUTH FAILED";note="CHECK PASSWORD";hint="HOLD 3S FOR SETUP";}
        else if(status==CYW43_LINK_NONET){state="NETWORK NOT FOUND";note="CHECK 2.4 GHZ WI-FI";hint="HOLD 3S FOR SETUP";}
        else if(status==CYW43_LINK_FAIL){state="WI-FI FAILED";note="RETRYING";}
        panel_progress(state,note,hint);return;
    }
#ifdef M2W_SPLIT
    if(!dcnet_enabled && (game_collision || ip_conflict || !game_live())){
        if(game_collision)panel_progress("DHCP CONFLICT","CHANGE PICO LEASE","HOLD 3S FOR SETUP");
        else if(ip_conflict)panel_progress("DC IP UNAVAILABLE","CHECK LAN SETTINGS","HOLD 3S FOR SETUP");
        else panel_progress("CHECKING DC IP","PLEASE WAIT","");
        return;
    }
#endif
#ifdef M2W_DCNET_REGIONS
    if(dcnet_enabled && !connected){
        char note[22];
        switch(regions.phase){
        case REGION_WAIT:case REGION_DNS:
            panel_progress("DCNET","FINDING SERVERS","PLEASE WAIT");break;
        case REGION_LIST:
            panel_progress("DCNET","GETTING REGIONS","PLEASE WAIT");break;
        case REGION_PING:
            snprintf(note,sizeof note,"ROUND %u OF 3",regions.round?regions.round%4:1);
            char replies[22];
            snprintf(replies,sizeof replies,"%u OF %u REPLIED",regions.answered%100,regions.count%100);
            panel_progress("TESTING REGIONS",note,replies);break;
        default:
            if(regions.best){
                snprintf(note,sizeof note,"DCNET   %u MS",regions.best->total/regions.best->samples);
                panel_progress(regions.best->name,note,"READY");
            }else panel_progress("DCNET READY","DEFAULT SERVER","NO REGION REPLY");
        }
        return;
    }
#endif
    if(live){
        const char *route="DIRECT",*kind="MODEM " MODEM_RATE;
#ifdef M2W_BBA
        if(eth_active)kind="BROADBAND";
#endif
#ifdef M2W_VPN
        if(vpn_game_session==id && vpn.ready && !tunnel.state)route="VPN";
#endif
        if(tunnel.state && tunnel.dcnet)route="DCNET";
        panel_live(route,kind,rates);return;
    }
    if(connected && tunnel.state){
        panel_progress(tunnel.dcnet?"CONNECTING TO DCNET":"DIALING RAW TCP","PLEASE WAIT","");return;
    }
#ifdef M2W_VPN
    if(profile_count && !dcnet_enabled && !vpn.ready){
        panel_progress(vpn.waiting?"VPN RETRY":vpn.resolving?"VPN DNS":"VPN CONNECTING","WAIT BEFORE DIALING","");return;
    }
#endif
    if(connected && carrier_lost)panel_progress("NO CARRIER","HANG UP AND REDIAL","");
    else if(connected && peer){
        const char *step=negotiation.stream[0].bytes?"WAITING FOR LCP":"WAITING FOR GAME";
        if(peer->phase==PPP_PHASE_AUTHENTICATE)step="AUTHENTICATING";
        else if(peer->phase==PPP_PHASE_NETWORK)step="WAITING FOR IPCP";
        else if(peer->phase>=PPP_PHASE_TERMINATE)step="LINK CLOSING";
        panel_progress("NEGOTIATING PPP",step,"");
    }
#ifdef MAPLE_DCNOW
    else if(connected && waiting_connect)panel_progress("DIALING","PREPARING DCNOW","");
#endif
    else if(connected && dialing)panel_progress("DIALING","STARTING PPP","");
#ifdef M2W_BBA
    else if(connected && eth_active && dcnet_enabled)panel_progress("DCNET","WAITING FOR BROADBAND","");
#endif
    else if(connected)panel_progress("MAPLE CONNECTED","WAITING FOR DIAL","");
    else panel_progress("READY",dcnet_enabled?"DCNET ENABLED":"WAITING FOR GAME","HOLD 3S FOR SETUP");
}
static void panel_poll(uint32_t now,int status,unsigned id){
    static uint32_t rendered,flushed;
    if(!panel_addr)return;
    if(now-rendered>=250000u){
        rendered=now;
        panel_state(now,status,id);
    }
    // One bounded transfer pair per millisecond. No traffic for unchanged tiles.
    if(pending && now-flushed>=1000u){
        // A tile occupies the I2C bus for about 0.6 ms. At 50/60 Hz
        // prefer the middle of the poll interval. Never wait for a poll.
        if(id && id==active){
            int32_t age=(int32_t)(now-last_poll);
            if(age<2500 || (age>=13000 && age<22000))return;
        }
        flushed=now;
        panel_flush();
    }
}
