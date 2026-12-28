// Dedicated LAN address. Consume every packet for this identity before lwIP
// can match a local listener. No socket or port translation for game traffic.
#pragma once
static int game_forward(struct pbuf *p,struct netif *input){
    bool out=input==&serial_net;
    if(!out && input!=game_lan)return 0;
    uint8_t h[80]={0};
    unsigned got=pbuf_copy_partial(p,h,sizeof h,0);
    ip_addr_t src,dst;
    memcpy(&src,h+12,4);memcpy(&dst,h+16,4);
    if(!out && game_collision && got>=20 && ip_addr_cmp(&dst,netif_ip4_addr(input))){
        pbuf_free(p);return 1;
    }
    if(!out && (got<20 || ip_addr_isany(&game_ip) || !ip_addr_cmp(&dst,&game_ip)))return 0;
    struct pbuf *b=NULL;
    unsigned ihl=(h[0]&15)*4,total=h[2]*256u+h[3],proto=h[9];
    unsigned min=proto==IP_PROTO_TCP?20:8;
    if(!game_live() || (h[0]>>4)!=4 || ihl<20 || got<ihl+min ||
       (h[6]&0xbf) || h[7] ||
       total<ihl+min || total>1500 || total>p->tot_len || !h[8] || inet_chksum(h,ihl))goto done;
    if(out){
        if(!network_up || !ip_addr_cmp(&src,&console) || !direct_unicast(&dst) ||
           ip_addr_cmp(&dst,&game_ip))goto done;
        if(total<p->tot_len)pbuf_realloc(p,total);
#ifdef M2W_VPN
        if(peer && vpn_outbound(p))goto done;
#endif
    }else if(!direct_unicast(&src) || ip_addr_cmp(&src,&game_ip))goto done;
    if(proto!=IP_PROTO_TCP && proto!=IP_PROTO_UDP)goto done;
#ifdef M2W_VPN
    // Never let a LAN packet impersonate a source routed through the VPN.
    if(!out && peer && vpn.ready && vpn_route(ovpn_info(vpn.client),lwip_ntohl(src.addr)))goto done;
#endif
    uint8_t *u=h+ihl;
    unsigned sport=u[0]*256u+u[1],dport=u[2]*256u+u[3],len=total-ihl;
    if(!sport || !dport)goto done;
    if(!out && !network_up){
        // Only the precise established/dialing raw modem tuple belongs to
        // local TCP. A temporary input identity is never registered for routing.
        if(proto==IP_PROTO_TCP && tunnel.pcb && tunnel.pcb->local_port==dport &&
           tunnel.pcb->remote_port==sport && ip_addr_cmp(&src,&tunnel.target) &&
           ip_addr_cmp(&tunnel.pcb->local_ip,&game_ip)){
            static struct netif raw;
            raw.flags=NETIF_FLAG_UP|NETIF_FLAG_LINK_UP;
            raw.ip_addr=game_ip;raw.netmask=game_mask;raw.gw=game_router;
            raw.mtu=1500;raw.output=input->output;raw.num=input->num;
            ip4_input(p,&raw);
            return 1;
        }
        goto done;
    }
    b=pbuf_alloc(PBUF_IP,len,PBUF_RAM);
    if(!b || pbuf_copy_partial(p,b->payload,len,ihl)!=len)goto done;
    if((proto==IP_PROTO_TCP || u[6] || u[7]) &&
       inet_chksum_pseudo(b,proto,len,&src,&dst))goto done;
    ip_addr_t remote=out?dst:src;
    if(out)src=game_ip;else dst=console;
    unsigned payload=len;
    if(proto==IP_PROTO_TCP){
        struct tcp_hdr *t=b->payload;
        unsigned flags=TCPH_FLAGS(t),th=TCPH_HDRLEN_BYTES(t);
        if(th<20 || th>len)goto done;
        payload-=th;
        // Track redirects only. Normal flows, including inbound opens,
        // are independent of the size of the translation table.
        if(out){
            bool lobby=afo_lobby(&dst,dport);
            bool translate=lobby;
#ifdef M2W_BBA
            bool forced_dns=eth_active && bba_force && dport==53 && !ip_addr_cmp(&dst,&resolver);
            translate|=forced_dns;
#endif
#ifdef M2W_VPN
            translate|=peer && vpn.ready && dport==vpn_rules.r[0].port &&
                dst.addr==lwip_htonl(vpn_rules.r[0].from);
#endif
            if(translate){
                const char *why=NULL;
                nat_flow *f=nat_lookup(true,&dst,sport,dport,flags,t->seqno,&why);
                if(!f)goto done;
#ifdef M2W_BBA
                if(forced_dns)f->remote=resolver;
#endif
                f->wan_port=sport;dst=f->remote;
                if(lobby)afo_active=true;
            }
        }else{
            const char *why=NULL;
            nat_flow *f=nat_lookup(false,&src,sport,dport,flags,t->seqno,&why);
            if(f){
                src=f->original;
                if(flags&TCP_ACK)f->established=true;
                if(flags&TCP_RST)f->wan_port=0;
                else if(afo_lobby(&src,sport))afo_replied=true;
            }
        }
        t->chksum=0;t->chksum=inet_chksum_pseudo(b,proto,len,&src,&dst);
    }else{
        if(u[4]*256u+u[5]!=len)goto done;
        payload-=8;
#ifdef MAPLE_DCNOW
        if(out && dport==53 && dc_enabled)dc_query((const uint8_t*)b->payload+8,payload);
#endif
        struct udp_hdr *udp=b->payload;
        // Track the DNS transaction so explicit queries to the configured
        // resolver do not inherit a previous query's gateway address.
        if(len>=10){
            uint16_t xid=pbuf_get_at(b,8)*256u+pbuf_get_at(b,9);
            unsigned slot=(sport^xid)%16;
            if(out && dport==53){
                bool proxy=ip_addr_cmp(&dst,&gateway);
#ifdef M2W_BBA
                if(eth_active)proxy=bba_force;
#endif
                game_dns[slot]=(struct game_query){sport,xid,sys_now(),proxy?dst:*IP_ADDR_ANY};
                if(proxy)dst=resolver;
            }else if(!out && sport==53 && ip_addr_cmp(&src,&resolver)){
                struct game_query *q=&game_dns[(dport^xid)%16];
                if(q->original.addr && q->port==dport && q->id==xid && sys_now()-q->at<30000)src=q->original;
            }
        }
        udp->chksum=0;udp->chksum=inet_chksum_pseudo(b,proto,len,&src,&dst);
        if(!udp->chksum)udp->chksum=0xffff;
#ifdef M2W_TIMING
        if(!out){
            udp_arrived=TIMING_US;
            lobby_receive(&src,sport,dport,payload,udp_arrived);
        }else if(timing_enabled && payload==8)
            lobby_send(&dst,dport,sport,!pbuf_memcmp(b,8,"\\status\\",8),TIMING_US);
#endif
    }
    err_t rc=out?ip4_output_if_src(b,&src,&dst,64,h[1],proto,game_lan):
                 send_console(b,&src,h[1],proto);
#ifdef M2W_TIMING
    if(out && proto==IP_PROTO_UDP && timing_enabled && rc==ERR_OK){
        if(timing.matched)timing_add(LT_UDP_OUT,TIMING_US-timing.input_stamp);
        else timing.skipped++;
    }
#endif
    if(!ip_addr_isany(&dbg.host)){
        const char *kind=proto==IP_PROTO_TCP?(out?"TCP_TX":"TCP_RX"):(out?"UDP_TX":"UDP_TO_PPP");
#ifdef M2W_BBA
        if(!out && proto==IP_PROTO_UDP && active==ethernet_token)kind="UDP_TO_BBA";
#endif
        if(rc!=ERR_OK)dbg.drops++;
        else if(out)dbg.tx++;
        else {dbg.rx++;dbg.passed++;}
        dbg_event(kind,&remote,out?dport:sport,out?sport:dport,out?sport:dport,payload,rc);
    }
done:
    if(b)pbuf_free(b);
    pbuf_free(p);
    return 1;
}
