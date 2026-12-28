// DHCP owns the physical interface throughout setup and gameplay.
#pragma once
static void game_event(struct netif *n,acd_callback_enum_t event){
    if(n!=game_lan || !game_probing)return;
    if(event==ACD_IP_OK){
        game_ready=true;ip_conflict=false;
    }else if(event==ACD_DECLINE){
        game_ready=game_probing=false;ip_conflict=true;conflict_time=sys_now();
#ifdef M2W_BBA
        if(bba_held)dbg_event("BBA_CONFLICT",&game_ip,0,0,0,0,-1);
#endif
    }
}
static void game_stop(void){
    game_ready=game_probing=false;ip_conflict=game_collision=false;
    if(game_attached){
        netif_set_link_callback(game_lan,NULL);
        acd_stop(&game_probe);acd_remove(game_lan,&game_probe);
        if(game_lan->input==game_ethernet)game_lan->input=game_parent;
    }
    game_attached=false;game_lan=NULL;
}
static void game_link(struct netif *n){
    if(n==game_lan){
        acd_stop(&game_probe);
        game_ready=game_probing=ip_conflict=false;
    }
}
static void lan_start(struct netif *n){
    game_stop();
    game_lan=n;
    game_parent=n->input;n->input=game_ethernet;
    acd_add(n,&game_probe,game_event);
    netif_set_link_callback(n,game_link);
    game_attached=true;
}
static void lan_poll(struct netif *n){
    if(game_lan!=n || n->input!=game_ethernet)lan_start(n);
    if(!netif_is_link_up(n) || ip4_addr_isany(netif_ip4_addr(n))){
        if(game_probing)game_link(n);
        return;
    }
    if(!ip4_addr_cmp(netif_ip4_addr(n),&game_lease) ||
       !ip4_addr_cmp(netif_ip4_netmask(n),&game_mask) ||
       !ip4_addr_cmp(netif_ip4_gw(n),&game_router))game_link(n);
    if(game_probing || (ip_conflict && sys_now()-conflict_time<30000u))return;
    game_lease=*netif_ip4_addr(n);game_mask=*netif_ip4_netmask(n);game_router=*netif_ip4_gw(n);
    game_ip=game_lease;
    ((uint8_t*)&game_ip)[3]=98;
    if(lan.mode==LAN_STATIC)game_ip=lan_ip(lan.ip);
#ifdef M2W_BBA
    if(bba_override.addr)game_ip=bba_override;
#endif
    game_collision=ip4_addr_cmp(&game_ip,&game_lease) || ip4_addr4(&game_lease)==98;
    // An old router reservation must never become a management lease.
    if(game_collision && dhcp_supplied_address(n)){
        dhcp_release_and_stop(n);
        game_collision=ip_conflict=true;conflict_time=sys_now();
        return;
    }
    if(game_collision || !ip4_addr_net_eq(&game_ip,&game_lease,&game_mask) ||
       ip4_addr_cmp(&game_ip,&game_router) || ip4_addr_isbroadcast(&game_ip,n) ||
       !(game_ip.addr & ~game_mask.addr) || ip4_addr1(&game_ip)>=224 ||
       !ip4_addr1(&game_ip) || ip4_addr1(&game_ip)==127){
        ip_conflict=true;conflict_time=sys_now();return;
    }
    ip_conflict=false;
    game_probing=true;
    acd_start(n,&game_probe,game_ip);
}
