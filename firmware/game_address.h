// Second LAN identity, without adding another routes/listeners interface to lwIP.
#pragma once
#include "lwip/dhcp.h"
#include "lwip/acd.h"
#include "netif/ethernet.h"

static struct netif *game_lan;
static struct acd game_probe;
static ip4_addr_t game_ip,game_lease,game_mask,game_router;
static bool game_ready,game_probing,game_attached;
static bool game_collision;
#ifdef M2W_BBA
static bool bba_force,bba_selected,bba_dhcp;
static ip4_addr_t bba_override;
static unsigned bba_held;
static void game_link(struct netif *);
#endif
static netif_input_fn game_parent;
static bool game_live(void){
    return game_ready && game_lan && netif_is_link_up(game_lan) &&
        ip4_addr_cmp(netif_ip4_addr(game_lan),&game_lease) &&
        ip4_addr_cmp(netif_ip4_netmask(game_lan),&game_mask) &&
        ip4_addr_cmp(netif_ip4_gw(game_lan),&game_router) &&
        !ip4_addr_cmp(&game_ip,&game_lease);
}
// Both CYW43 and ASIX submit Ethernet frames through netif->input. Leave
// the original frame with lwIP for ACD, ARP cache maintenance and DHCP.
static err_t game_ethernet(struct pbuf *p,struct netif *n){
    if(n==game_lan && game_live() && p->len>=42 && n->hwaddr_len==6){
        const uint8_t *q=p->payload;
        if(!memcmp(q+12,"\x08\x06\x00\x01\x08\x00\x06\x04\x00\x01",10) &&
           !memcmp(q+38,&game_ip,4) && !memcmp(q+6,q+22,6) && !(q[6]&1) &&
           memcmp(q+6,n->hwaddr,6) && memcmp(q+28,&game_ip,4)){
            struct pbuf *r=pbuf_alloc(PBUF_RAW,42,PBUF_RAM);
            if(r){
                uint8_t *out=r->payload;
                memcpy(out,q+6,6);memcpy(out+6,n->hwaddr,6);
                memcpy(out+12,q+12,10);out[21]=2;
                memcpy(out+22,n->hwaddr,6);memcpy(out+28,&game_ip,4);
                memcpy(out+32,q+22,10);
                n->linkoutput(n,r);pbuf_free(r);
            }
        }
    }
    return game_parent(p,n);
}
