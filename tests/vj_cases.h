// Exercise real PPPoS framing in both directions. Observe the decoded
// packet before the normal IP hook can rewrite endpoints or consume it.
static struct netif *vj_destination;
static uint8_t expected_ip[77];
err_t __real_ip4_input(struct pbuf *,struct netif *);
err_t __wrap_ip4_input(struct pbuf *p,struct netif *net){
    if(!vj_destination)return __real_ip4_input(p,net);
    assert(net==vj_destination && p->tot_len==sizeof expected_ip);
    assert(!pbuf_memcmp(p,0,expected_ip,sizeof expected_ip));
    vj_destination=NULL;
    pbuf_free(p);
    return ERR_OK;
}

static void vj_client_options(unsigned id){
    client->ipcp_wantoptions.neg_vj=id!=2 && id!=3;
    client->ipcp_allowoptions.neg_vj=id!=2 && id!=4;
    client->ipcp_wantoptions.cflag=client->ipcp_allowoptions.cflag=id==5;
    if(id==5)client->ipcp_wantoptions.maxslotindex=2;
}

static void vj_stream(ppp_pcb *from,ppp_pcb *to,bool enabled,unsigned port){
    assert(!!from->ipcp_hisoptions.neg_vj==enabled);
    assert(!!to->ipcp_gotoptions.neg_vj==enabled);
    for(unsigned k=0;k<3;k++){
        assert(!used(&up) && !used(&down));
        struct pbuf *p=pbuf_alloc(PBUF_IP,57,PBUF_RAM);
        assert(p);
        memset(p->payload,0,57);
        struct tcp_hdr *t=p->payload;
        t->src=lwip_htons(port);t->dest=lwip_htons(3200);
        t->seqno=lwip_htonl(100+37*k);
        TCPH_HDRLEN_FLAGS_SET(t,5,TCP_ACK);
        memset((uint8_t*)t+20,0x7d+k,37);
        const ip4_addr_t *src=netif_ip4_addr(from->netif),*dst=netif_ip4_addr(to->netif);
        t->chksum=inet_chksum_pseudo(p,IP_PROTO_TCP,57,src,dst);
        assert(ip4_output_if_src(p,src,dst,64,0,IP_PROTO_TCP,from->netif)==ERR_OK);
        assert(p->tot_len==sizeof expected_ip);
        memcpy(expected_ip,p->payload,sizeof expected_ip);
        pbuf_free(p);
        uint8_t frame[256],prefix[16];
        unsigned n=from==peer?used(&down):used(&up);
        assert(n && n<=sizeof frame);
        if(from==peer)take(&down,frame,n);else take(&up,frame,n);
        unsigned count=0;
        for(unsigned i=1;i<n && count<sizeof prefix;i++){
            if(frame[i]==0x7d){assert(++i<n);prefix[count++]=frame[i]^32;}
            else prefix[count++]=frame[i];
        }
        assert(count==sizeof prefix);
        unsigned at=prefix[0]==255?2:0;
        if(!prefix[at])at++;
        assert(prefix[at++]==(enabled?(k?0x2d:0x2f):0x21));
        if(enabled && k)assert(!!(prefix[at]&NEW_C)==!from->ipcp_hisoptions.cflag);
        if(enabled && !k)assert(prefix[at+9]<=from->ipcp_hisoptions.maxslotindex);
        vj_destination=to->netif;
        pppos_input(to,frame,n);
        assert(!vj_destination);
    }
}
static void check_vj(unsigned id){
    if(id==1){
        // Explicit slot with no seed must not initialize a decoder from deltas.
        uint8_t bad[]={NEW_C|NEW_S,0,0,0,1};
        struct pbuf *p=pbuf_alloc(PBUF_RAW,sizeof bad,PBUF_RAM);
        assert(p && pbuf_take(p,bad,sizeof bad)==ERR_OK);
        assert(vj_uncompress_tcp(&p,&peer->vj_comp)<0);
        pbuf_free(p);
    }
    for(unsigned port=9000;port<(id==5?9006:9001);port++){
        vj_stream(peer,client,id!=2 && id!=3,port);
        vj_stream(client,peer,id!=2 && id!=4,port);
    }
    if(id==1){
        // Zero prefix requires two more bytes for the encoded sequence delta.
        uint8_t short_delta[]={NEW_C|NEW_S,peer->vj_comp.last_recv,0,0,0};
        struct pbuf *p=pbuf_alloc(PBUF_RAW,sizeof short_delta,PBUF_RAM);
        assert(p && pbuf_take(p,short_delta,sizeof short_delta)==ERR_OK);
        assert(vj_uncompress_tcp(&p,&peer->vj_comp)<0);
        pbuf_free(p);
    }
    printf("PPP TCP round trips %u, TX VJ %d RX VJ %d passed\n",id,
           peer->ipcp_hisoptions.neg_vj,peer->ipcp_gotoptions.neg_vj);
}
