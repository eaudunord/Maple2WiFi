// Run inside test_direct.c with real lwIP PPP peers and a simulated clock.
static void inject_control(unsigned proto,unsigned code,unsigned id,const uint8_t *body,
                           unsigned n,int corrupt,int shared){
    uint8_t raw[64]={255,3,proto>>8,proto,code,id,0,4+n};
    assert(n<=sizeof raw-10);
    if(n)memcpy(raw+8,body,n);
    unsigned bytes=4+raw[7],fcs=0xffff;
    for(unsigned i=0;i<bytes;i++){
        fcs^=raw[i];
        for(unsigned bit=0;bit<8;bit++)fcs=(fcs>>1)^((fcs&1)?0x8408:0);
    }
    fcs^=0xffff;
    raw[bytes]=fcs^corrupt;raw[bytes+1]=fcs>>8;
    uint8_t frame[2*sizeof raw+2]={0x7e};unsigned len=1;
    for(unsigned i=0;i<bytes+2;i++){
        unsigned v=raw[i];
        if(v<32 || v==0x7d || v==0x7e){frame[len++]=0x7d;v^=32;}
        frame[len++]=v;
    }
    frame[len++]=0x7e;
    for(unsigned i=shared;i<len;i++)pppos_input(peer,frame+i,1);
}
static void control_frame(unsigned proto,unsigned code,int corrupt,int shared){
    uint8_t zeros[4]={0};
    inject_control(proto,code,0x7e,zeros,code==1?0:4,corrupt,shared);
}
#ifndef M2W_VPN
// Reproduce the captured Power Smash LCP options and magic rejection.
// From the new PAP offer onward this is a simulated cooperative console.
static void check_pap_dial(void){
    IP4_ADDR(&dbg.host,198,51,100,21);
    begin_ppp();
    const uint8_t req[]={1,4,2,0,7,2,8,2,2,6,0,0,0,0};
    inject_control(0xc021,1,62,req,sizeof req,0,0);
    struct TraceRecord *r=negotiation.records;
    assert(negotiation.queued==2 && r[0].code==1 && r[1].code==2 && r[1].id==62);
    unsigned i=0;
    while(i<r[0].n && r[0].options[i]!=5)i+=r[0].options[i+1];
    assert(i+6<=r[0].n);
    inject_control(0xc021,4,r[0].id,r[0].options+i,6,0,0);
    assert(negotiation.queued==3 && r[2].code==1);
    const uint8_t offer[]={2,6,0,0,0,0,3,4,0xc0,0x23,7,2,8,2};
    assert(r[2].n==sizeof offer && !memcmp(r[2].options,offer,sizeof offer));
    inject_control(0xc021,2,r[2].id,offer,sizeof offer,0,0);
    assert(peer->phase==PPP_PHASE_AUTHENTICATE && negotiation.queued==3);
    // The previous firmware saw this NAK hundreds of times before login.
    const uint8_t vj[]={2,6,0,0x2d,15,0};
    inject_control(0x8021,3,1,vj,sizeof vj,0,0);
    assert(negotiation.queued==3 && !network_up);
    uint8_t pap[]={2,'d','c',2,0x7e,0x7d};
    inject_control(0xc023,1,63,pap,sizeof pap,1,0);
    inject_control(0xc023,1,63,pap,sizeof pap-1,0,0);
    assert(negotiation.queued==3);
    inject_control(0xc023,1,63,pap,sizeof pap,0,0);
    assert(negotiation.queued==5 && r[3].proto==0xc023 && r[3].code==2 && r[3].id==63);
    assert(r[4].proto==0x8021 && r[4].code==1);
    inject_control(0xc023,1,63,pap,sizeof pap,0,0);
    assert(negotiation.queued==6 && r[5].proto==0xc023 && r[5].code==2);
    const uint8_t first[]={2,6,0,0x2d,15,1,3,6,10,77,0,1};
    assert(r[4].n==sizeof first && !memcmp(r[4].options,first,sizeof first));
    inject_control(0x8021,3,r[4].id,vj,sizeof vj,0,0);
    uint8_t offer_ip[]={2,6,0,0x2d,15,0,3,6,0,0,0,0};
    inject_control(0x8021,1,64,offer_ip,sizeof offer_ip,0,0);
    assert(negotiation.queued==8 && r[6].code==1 && r[6].n==sizeof first);
    uint8_t second[]={2,6,0,0x2d,15,0,3,6,10,77,0,1};
    assert(!memcmp(r[6].options,second,sizeof second));
    inject_control(0x8021,2,r[6].id,second,sizeof second,0,0);
    uint8_t ip[]={3,6,10,77,0,2};
    assert(r[7].code==3 && r[7].n==6 && !memcmp(r[7].options,ip,6));
    memcpy(offer_ip+6,ip,6);
    inject_control(0x8021,1,65,offer_ip,sizeof offer_ip,0,0);
    assert(peer->vj_enabled && !peer->vj_comp.compressSlot);
    assert(peer->ipcp_gotoptions.neg_vj && !peer->ipcp_gotoptions.cflag);
    assert(network_up && peer->peer_mru==512);
    puts("512 MRU, magic reject, bad and duplicate PAP, IPCP VJ 0f01 to 0f00 passed");
}
#endif
static void send_control(unsigned proto,unsigned code,int corrupt){
    control_frame(proto,code,corrupt,0);
}
// Check wire bytes independently of lwIP's permissive RX decoder. Both
// control and IP go through the real PPP encoder at the same clock tick.
static void check_flags(void){
    assert(!used(&down));
    for(unsigned i=0;i<3;i++){
        // Shared boundary on the middle request. Each byte is a separate input.
        control_frame(0xc021,9,0,i==1);
        uint8_t response[64];
        unsigned n=used(&down);
        assert(n>=12 && n<=sizeof response);
        take(&down,response,n);
        assert(response[0]==0x7e && response[n-1]==0x7e);
        for(unsigned k=1;k<n-1;k++)assert(response[k]!=0x7e);
    }
    struct udp_pcb *s=udp_new();
    assert(s && udp_bind(s,&console,27960)==ERR_OK);
    int port=9000;
    IP4_ADDR(&expected_udp,192,0,2,23);
    udp_recv(s,receive_test,&port);
    struct udp_pcb *src=udp_new();
    assert(src && udp_bind(src,IP_ADDR_ANY,port)==ERR_OK);
    // Escaping makes this datagram larger than the encoder's output buffer.
    size=1500;
    for(unsigned i=0;i<1472;i++)wire[i+28]=i%2?0x7d:0x7e;
    unsigned before=rx_count;
    for(unsigned j=0;j<2;j++){
        struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,1472,PBUF_RAM);
        assert(p && pbuf_take(p,wire+28,1472)==ERR_OK);
        assert(udp_sendto_if_src(src,p,&console,27960,&serial_net,&expected_udp)==ERR_OK);
        pbuf_free(p);
        unsigned n=used(&down);
        uint8_t frame[3200];
        assert(n>2944 && n<=sizeof frame);
        take(&down,frame,n);
        assert(frame[0]==0x7e && frame[n-1]==0x7e);
        for(unsigned i=1;i<n-1;i++)assert(frame[i]!=0x7e);
        // Split after an escape, then at the Maple transfer limit.
        unsigned end=1;
        while(end<n && frame[end]!=0x7d)end++;
        assert(end+1<n);
        pppos_input(client,frame,++end);
        while(end<n){
            unsigned chunk=n-end>192?192:n-end;
            pppos_input(client,frame+end,chunk);
            end+=chunk;
        }
        assert(rx_count==before+j+1);
    }
    udp_remove(src);udp_remove(s);
    puts("Explicit LCP and IPv4 boundaries, shared RX flags and split escapes passed");
}
static void check_control(void){
    assert(peer->lcp_fsm.state==PPP_FSM_OPENED && peer->ipcp_fsm.state==PPP_FSM_OPENED);
    assert(!used(&down));
    send_control(0xc021,9,1);
    assert(!used(&down));
    for(unsigned i=0;i<3;i++){
        unsigned codes[]={9,99,1},replies[]={10,7,8};
        send_control(i==2?0x8031:0xc021,codes[i],0);
        uint8_t data[256];unsigned n=used(&down);assert(n && n<=sizeof data);
        take(&down,data,n);
        TraceStream traced={0};
        for(unsigned j=0;j<n;j++){
            if(data[j]==0x7e){
                if(traced.len)trace_frame(&traced,1);
                traced.len=0;
            }else if(data[j]==0x7d)traced.escape=1;
            else{
                assert(traced.len<sizeof traced.prefix);
                traced.prefix[traced.len++]=data[j]^(traced.escape?32:0);
                traced.escape=0;
            }
        }
        assert(negotiation.queued==1);
        assert(negotiation.records[0].proto==0xc021 && negotiation.records[0].code==replies[i]);
        negotiation.queued=0;
    }
    puts("PPP split framing, escaped ID, bad FCS, Echo, Code-Reject and Protocol-Reject passed");
}
static void check_padding(void){
    uint8_t raw[48]={0x45,0,0,44,0,0,0,0,64,6,0,0,10,77,0,2,192,0,2,7,
        4,97,0,80,0,0,0,1,0,0,0,0,0x60,2,0x10,0,0,0,0,0,2,4,5,180,1,2,3,4};
    ip_addr_t dst;memcpy(&dst,raw+16,4);
    uint16_t sum=inet_chksum(raw,20);memcpy(raw+10,&sum,2);
    struct pbuf *seg=pbuf_alloc(PBUF_RAW,24,PBUF_RAM);
    assert(seg && pbuf_take(seg,raw+20,24)==ERR_OK);
    sum=inet_chksum_pseudo(seg,6,24,&console,&dst);
    pbuf_free(seg);memcpy(raw+36,&sum,2);
    for(unsigned i=0;i<3;i++){
        unsigned n=i==1?43:48;
        if(i==2)raw[42]^=1;
        struct pbuf *p=pbuf_alloc(PBUF_RAW,n,PBUF_RAM);
        assert(p && pbuf_take(p,raw,n)==ERR_OK);
        size=0;assert(maple_input(p,&serial_net));
        assert(size==(i?0:44));
    }
    clear_ports();
    puts("Padded 44-byte TCP SYN, truncation and corrupt option tests passed");
}
static void check_renegotiation(unsigned id){
    assert(network_up && port_for(9000,ms));
    send_control(0x8021,1,0);
    assert(!network_up && !peer->if4_up && !dead);
    for(unsigned i=0;i<SLOTS;i++)assert(!ports[i].socket);
    for(int i=0;i<1500 && !(network_up && client_up && client->if4_up);i++)tick(id);
    assert(network_up && client->if4_up && peer->if4_up);
    puts("IPCP renegotiation cleared old mappings and restored IPv4");
}
