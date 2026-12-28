// Direct mode only. Never claim the Dreamcast's PPP address in bridge mode.
#pragma once
#include "lwip/dhcp.h"
#include "lwip/acd.h"

enum { LAN_DHCP, LAN_STATIC, LAN_UPNP };
typedef struct { uint8_t mode,ip[4],mask[4],gateway[4]; } lan_settings;
static const volatile struct {
    char marker[16];
    lan_settings settings;
} lan_config={"MAPLE-LAN-CFG01",{0}};
static lan_settings lan;
#ifndef M2W_SPLIT
static struct acd probe;
#endif
static bool ip_conflict;
static uint32_t conflict_time;

static ip4_addr_t lan_ip(const uint8_t bytes[4]){
    ip4_addr_t ip;
    memcpy(&ip.addr,bytes,4);
    return ip;
}

#ifdef M2W_SPLIT
#include "game_lan.h"
#else
static void static_event(struct netif *n,acd_callback_enum_t event){
    if(event==ACD_IP_OK && netif_is_link_up(n)){
        ip4_addr_t ip=lan_ip(lan.ip),mask=lan_ip(lan.mask),gw=lan_ip(lan.gateway);
        netif_set_addr(n,&ip,&mask,&gw);
        ip_conflict=false;
    }else if(event==ACD_DECLINE){
        netif_set_addr(n,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4);
        ip_conflict=true;
        conflict_time=sys_now();
    }
}
static void static_link(struct netif *n){
    acd_stop(&probe);
    netif_set_addr(n,IP4_ADDR_ANY4,IP4_ADDR_ANY4,IP4_ADDR_ANY4);
    ip_conflict=false;
    if(netif_is_link_up(n))acd_start(n,&probe,lan_ip(lan.ip));
}

static void lan_start(struct netif *n){
    if(lan.mode!=LAN_STATIC)return;
    // The CYW43 driver attaches DHCP when station mode is enabled, before
    // association. Stop it before the first link-up and probe on every join.
    dhcp_release_and_stop(n);
    acd_add(n,&probe,static_event);
    netif_set_link_callback(n,static_link);
    static_link(n);
}
static void lan_poll(struct netif *n){
    if(ip_conflict && netif_is_link_up(n) && sys_now()-conflict_time>=30000u)
        static_link(n);
}
#endif
