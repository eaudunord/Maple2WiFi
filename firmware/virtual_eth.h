// Point-to-point Ethernet on Maple. No bridging or DHCP on the physical LAN.
// Each record is a two-byte big-endian length followed by one Ethernet frame.
#pragma once
static const uint8_t eth_dc[6]={2,0x4d,0x32,0x57,0,2},eth_gw[6]={2,0x4d,0x32,0x57,0,1};
static uint8_t eth_buf[1514],eth_reply[1516];
static unsigned eth_u16(const uint8_t *p){return 256u*p[0]+p[1];}
static void eth_set(uint8_t *p,unsigned v){p[0]=v>>8;p[1]=v;}
static err_t eth_emit(unsigned type,unsigned n){
    if(n>1500 || used(&down)+n+16>CAP){flow.overflow++;return ERR_MEM;}
    eth_set(eth_reply,n+14);
    if(type==0x800 && n>=20 && !memcmp(eth_reply+32,"\xff\xff\xff\xff",4))
        memset(eth_reply+2,255,6);
    else memcpy(eth_reply+2,eth_dc,6);
    memcpy(eth_reply+8,eth_gw,6);
    eth_set(eth_reply+14,type);
    put(&down,eth_reply,n+16);
    return ERR_OK;
}
static err_t eth_output(struct netif *net,struct pbuf *p,const ip4_addr_t *dst){
    if(p->tot_len>1500 || pbuf_copy_partial(p,eth_reply+16,p->tot_len,0)!=p->tot_len)return ERR_BUF;
    return eth_emit(0x800,p->tot_len);
}
#ifdef M2W_SPLIT
static void bba_reset(void){
    bba_held=0;
    bba_selected=bba_dhcp=false;
    if(bba_override.addr){
        bba_override.addr=0;
        if(game_lan)game_link(game_lan);
    }
}
// Claim only the first valid source of this Maple session. Never give up the
// management lease to satisfy a console request. Hold the original frame in
// eth_buf while lwIP probes the physical LAN, backpressuring further frames.
static bool bba_source(const uint8_t *src,unsigned size){
    ip4_addr_t ip;
    memcpy(&ip,src,4);
    if(!game_lan || !direct_unicast(&ip) || ip4_addr_cmp(&ip,&game_lease) ||
       ip4_addr_cmp(&ip,&game_router) || !ip4_addr_net_eq(&ip,&game_lease,&game_mask) ||
       !(ip.addr & ~game_mask.addr) || ip4_addr_isbroadcast(&ip,game_lan)){
        dbg_event("BBA_INVALID",&ip,0,0,0,size,-1);
        return false;
    }
    if(!ip4_addr_cmp(&ip,&console)){
        if(bba_selected || bba_dhcp){
            dbg_event("BBA_ADDRESS",&ip,0,0,0,size,-1);
            return false;
        }
        console=ip;
        if(!bba_force){
            game_link(game_lan);
            bba_override=ip;
            dbg_event("BBA_PROBE",&ip,0,0,0,size,0);
        }else{
            // Keep this address private. game_forward translates both ways.
            dbg_event("BBA_ALIAS",&ip,0,0,0,size,0);
        }
    }
    bba_selected=true;
    if(!game_live() || (!bba_force && !ip4_addr_cmp(&game_ip,&console))){
        bba_held=size;
        return false;
    }
    return true;
}
#endif
static void eth_dhcp(const uint8_t *q,unsigned n){
    if(n<240 || q[0]!=1 || q[1]!=1 || q[2]!=6 || memcmp(q+28,eth_dc,6) ||
       memcmp(q+236,"\x63\x82\x53\x63",4))return;
    unsigned msg=0;
    for(unsigned i=240;i<n;){
        unsigned key=q[i++];
        if(key==255)break;
        if(!key)continue;
        if(i>=n)return;
        unsigned len=q[i++];
        if(len>n-i)return;
        if(key==53 && len==1)msg=q[i];
        i+=len;
    }
    if(msg!=1 && msg!=3)return;
#ifdef M2W_SPLIT
    if((bba_selected && !bba_dhcp) || !game_live())return;
    bba_dhcp=true;
#endif
    uint8_t *ip=eth_reply+16,*r=ip+28;
    memset(ip,0,328);
    ip[0]=0x45;ip[8]=64;ip[9]=17;
    eth_set(ip+2,328);memcpy(ip+12,&gateway,4);memset(ip+16,255,4);
    uint16_t sum=inet_chksum(ip,20);memcpy(ip+10,&sum,2);
    eth_set(ip+20,67);eth_set(ip+22,68);eth_set(ip+24,308);
    r[0]=2;r[1]=1;r[2]=6;memcpy(r+4,q+4,4);memcpy(r+10,q+10,2);
    memcpy(r+16,&console,4);memcpy(r+20,&gateway,4);memcpy(r+28,eth_dc,6);
    memcpy(r+236,q+236,4);
    uint8_t opts[]={53,1,msg==1?2:5,54,4,10,77,0,1,51,4,0,1,81,128,
                          1,4,255,255,255,0,3,4,10,77,0,1,6,4,10,77,0,1,255};
#ifdef M2W_SPLIT
    memcpy(opts+5,&gateway,4);memcpy(opts+17,&game_mask,4);
    memcpy(opts+23,&gateway,4);memcpy(opts+29,&resolver,4);
#endif
    memcpy(r+240,opts,sizeof opts);
    dbg_event(msg==1?"BBA_OFFER":"BBA_ACK",&console,67,68,0,n,eth_emit(0x800,328));
}
static void eth_input(unsigned n){
    uint8_t *ip=eth_buf+14;
    if(memcmp(eth_buf+6,eth_dc,6))return;
    unsigned type=eth_u16(eth_buf+12);
    if(type==0x806 && n>=42 && eth_u16(ip+6)==1){
#ifdef M2W_SPLIT
        if(memcmp(ip,"\x00\x01\x08\x00\x06\x04",6) || memcmp(ip+8,eth_dc,6))return;
        // Zero sender = ARP duplicate-address probe, not a configured IP.
        if(!memcmp(ip+14,"\0\0\0\0",4) || !bba_source(ip+14,n))return;
        ip_addr_t target;memcpy(&target,ip+24,4);
        if(!direct_unicast(&target) || ip_addr_cmp(&target,&console) ||
           !ip4_addr_net_eq(&target,&console,&game_mask))return;
#else
        if(memcmp(ip+24,&gateway,4))return;
#endif
        uint8_t *r=eth_reply+16;
        memcpy(r,ip,6);eth_set(r+6,2);
        memcpy(r+8,eth_gw,6);memcpy(r+14,ip+24,4);
        memcpy(r+18,ip+8,10);
        dbg_event("BBA_ARP",&console,0,0,0,28,eth_emit(0x806,28));
        return;
    }
    if(type!=0x800 || n<34 || ip[0]>>4!=4)return;
    unsigned len=eth_u16(ip+2),ihl=(ip[0]&15)*4;
    if(ihl<20 || len<ihl || len>n-14 || inet_chksum(ip,ihl))return;
    if(ip[9]==17 && len>=ihl+8 && eth_u16(ip+ihl)==68 && eth_u16(ip+ihl+2)==67){
        eth_dhcp(ip+ihl+8,len-ihl-8);return;
    }
#ifdef M2W_SPLIT
    if(!bba_source(ip+12,n))return;
#else
    if(memcmp(ip+12,&console,4)){
        dbg_event("BBA_ADDRESS",&console,0,0,0,len,-1);return;
    }
#endif
    struct pbuf *p=pbuf_alloc(PBUF_LINK,len,PBUF_RAM);
    if(!p){flow.failed++;return;}
    memcpy(p->payload,ip,len);
#ifdef M2W_SPLIT
    if(!forward_packet(p,&serial_net,true))pbuf_free(p);
#else
    if(!maple_input(p,&serial_net))pbuf_free(p);
#endif
}
static void eth_one(void){
#ifdef M2W_SPLIT
    if(bba_held){
        if(!game_live() || (!bba_force && !ip4_addr_cmp(&console,&game_ip)))return;
        unsigned len=bba_held;bba_held=0;
        dbg_event("BBA_READY",&console,0,0,0,len,0);
        eth_input(len);
        return;
    }
#endif
    unsigned n=used(&up),t=up.tail;
    if(!n)return;
    if(n<2){if(closed_token==active && used(&up)==n)up.tail=t+n;return;}
    if(used(&down)>CAP-FLOW_RESERVE)return;
    unsigned len=256u*up.data[t&(CAP-1)]+up.data[(t+1)&(CAP-1)];
    if(len<14 || len>sizeof eth_buf){
        dbg_event("BBA_FRAME_ERROR",&console,0,0,0,len,-1);
        disconnect_session(active);return;
    }
    if(n<len+2){
        if(closed_token==active && used(&up)==n)up.tail=t+n;
        return;
    }
#ifdef MAPLE_DCNOW
    // First complete guest frame (including DHCP or static ARP). Do not
    // consume or manufacture a reply until setup completes or fails open.
#ifdef M2W_DCLOAD
    if(active!=dev_token && dc_hold(active))return;
#else
    if(dc_hold(active))return;
#endif
#endif
#ifdef M2W_TIMING
    timing_input(t+len+1,1);
#endif
    up.tail=t+2;take(&up,eth_buf,len);
    eth_input(len);
#ifdef M2W_TIMING
    timing.matched=0;
#endif
}
static void eth_poll(void){
    drain_console();
    // Drain one bounded burst before display/debug work. Yield on a
    // partial record, address probe, backpressure or session transition.
    for(unsigned i=0;i<4;i++){
        unsigned before=up.tail;
        eth_one();
        if(up.tail==before || !used(&up) || active!=desired)break;
#ifdef M2W_SPLIT
        if(bba_held)break;
#endif
    }
}
static void eth_start(void){
#ifdef M2W_SPLIT
    bba_selected=bba_dhcp=false;bba_held=0;
    gateway=game_router;console=game_ip;
#else
    IP4_ADDR(&gateway,10,77,0,1);IP4_ADDR(&console,10,77,0,2);
#endif
    memset(&serial_net,0,sizeof serial_net);
    serial_net.output=eth_output;serial_net.mtu=1500;
    serial_net.flags=NETIF_FLAG_UP|NETIF_FLAG_LINK_UP;
    // Only the local virtual adapter may receive packets from the LAN.
    eth_active=true;network_up=!dcnet_enabled;
    dbg_event("BBA_OPEN",&console,0,0,0,0,0);
}
