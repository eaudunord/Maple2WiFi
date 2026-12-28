#define main ppp_test_main
#include "test_direct.c"
#undef main

int main(int argc,char **argv){
    lwip_init();afo_init();
    ip_addr_t ip,mask,gw;
    IP4_ADDR(&ip,198,51,100,11);IP4_ADDR(&mask,255,255,255,0);IP4_ADDR(&gw,198,51,100,1);
    IP4_ADDR(&resolver,192,0,2,53);
    netif_add(&wifi,&ip,&mask,&gw,NULL,init_wifi,ip4_input);
    netif_set_default(&wifi);netif_set_up(&wifi);netif_set_link_up(&wifi);
    IP4_ADDR(&dbg.host,198,51,100,21);timing_enabled=1;
    uint8_t q[204]={2,0xc0,0xe0,0x80,0,1,0,0,1,0,0,3};
    assert(!exchange_frame(q,12,1000));
    direct_poll(desired,1000);
    assert(online && network_up && eth_active && !peer);
    assert(exchange_frame(q,12,2000)==12 && reply[11]==3);
    if(argc==3){
        FILE *f=fopen(argv[1],"rb");assert(f);
        unsigned n=fread(eth_buf,1,sizeof eth_buf,f);fclose(f);
        assert(n>=14);eth_input(n);assert(used(&down));
        f=fopen(argv[2],"wb");assert(f);
        assert(fwrite(eth_reply,1,used(&down),f)==used(&down));fclose(f);
        return 0;
    }
    q[7]=1;q[8]=2;q[11]=1;assert(!exchange_frame(q,12,3000));q[11]=3;
    q[0]=14;q[9]=48;
    uint8_t *e=q+14,*p=e+14;
    eth_set(q+12,46);memcpy(e,eth_gw,6);memcpy(e+6,eth_dc,6);eth_set(e+12,0x800);
    p[0]=0x45;p[8]=64;p[9]=17;eth_set(p+2,32);
    ip_addr_t remote;IP4_ADDR(&remote,192,0,2,40);
    memcpy(p+12,&console,4);memcpy(p+16,&remote,4);
    uint16_t sum=inet_chksum(p,20);memcpy(p+10,&sum,2);
    eth_set(p+20,12345);eth_set(p+22,7807);eth_set(p+24,12);memcpy(p+28,"test",4);
    assert(exchange_frame(q,60,3000)==12);
    ms=4;direct_poll(desired,4000);
    assert(size==32 && !memcmp(wire+28,"test",4));
    from_wifi(&remote,7807,eth_u16(wire+20),false);
    q[0]=2;q[7]++;q[9]=0;q[10]=192;
    assert(exchange_frame(q,12,5000)==60);
    assert(eth_u16(reply+12)==46 && !memcmp(reply+14,eth_dc,6) && !memcmp(reply+56,"peer",4));
    timing_collect();
    assert(timing.metric[LT_POLL].count && timing.metric[LT_UDP_IN].count && timing.metric[LT_UDP_OUT].count);
    ms=2200;dbg_poll(&wifi);
    assert(size>28 && size<sizeof wire && eth_u16(wire+22)==DBG_PORT);
    wire[size]=0;
    assert(strstr((char*)wire+28,"LATENCY_US ") && strstr((char*)wire+28,"BBA_OPEN"));
    if(getenv("M2W_TEST_LOG"))printf("%s",wire+28);
    uint8_t dhcp[244]={1,1,6,0,1,2,3,4};
    memcpy(dhcp+28,eth_dc,6);
    memcpy(dhcp+236,"\x63\x82\x53\x63\x35\x01\x01\xff",8);
    for(unsigned i=1;i<=3;i+=2){
        dhcp[242]=i;eth_dhcp(dhcp,sizeof dhcp);
        assert(eth_reply[2]==255 && used(&down)==344 && eth_reply[286]==(i==1?2:5));
        assert(!memcmp(eth_reply+48,dhcp+4,4) && !memcmp(eth_reply+60,&console,4));
        assert(!inet_chksum(eth_reply+16,20));down.tail=down.head;
    }
    memcpy(eth_buf+6,eth_dc,6);eth_set(eth_buf+12,0x806);eth_set(eth_buf+20,1);
    memcpy(eth_buf+22,eth_dc,6);memcpy(eth_buf+28,&console,4);memcpy(eth_buf+38,&gateway,4);
    eth_input(42);assert(used(&down)==44 && eth_u16(eth_reply+22)==2);
    assert(!memcmp(eth_reply+30,&gateway,4));down.tail=down.head;
    eth_set(eth_buf+12,0x800);memcpy(eth_buf+14,p,20);p=eth_buf+14;
    p[9]=6;eth_set(p+2,40);eth_set(p+10,0);
    sum=inet_chksum(p,20);memcpy(p+10,&sum,2);
    struct pbuf *syn=pbuf_alloc(PBUF_RAW,20,PBUF_RAM);
    assert(syn);memset(syn->payload,0,20);
    struct tcp_hdr *tcp=syn->payload;
    tcp->src=lwip_htons(12346);tcp->dest=lwip_htons(443);TCPH_HDRLEN_FLAGS_SET(tcp,5,TCP_SYN);
    tcp->chksum=inet_chksum_pseudo(syn,6,20,&console,&remote);
    memcpy(p+20,syn->payload,20);pbuf_free(syn);eth_input(54);
    unsigned port=eth_u16(wire+20);check_tcp_wire(ip,remote,port,443);
    from_wifi(&remote,443,port,true);
    assert(used(&down)==56 && eth_u16(eth_reply+38)==12346);down.tail=down.head;
    q[7]++;q[0]=3;q[9]=1;
    assert(exchange_frame(q,16,6000)==12);
    q[7]++;q[0]=2;q[8]=3;q[9]=q[10]=0;
    assert(!exchange_frame(q,12,7000));direct_poll(desired,8000);
    assert(!requested_session(9000));direct_poll(0,9000);
    assert(!eth_active && !network_up);
    // Reuse the device with a wide-format resident.
    uint8_t wide[528]={2,0xc0,0xe0,0x80,0,1,0,0,1,0,0,4};
    assert(!exchange_frame(wide,12,10000));direct_poll(desired,10000);
    assert(exchange_frame(wide,12,11000)==12 && reply[11]==4);
    // Optional replay of selected Flycast DATA requests, with gaps removed.
    if(argc==2){
        FILE *src=fopen(argv[1],"rb");assert(src);
        uint8_t frame[540];unsigned seq=0;
        while(fread(frame,1,1,src)==1){
            unsigned n=frame[0]*4u+4;
            assert(n>=28 && n<=sizeof frame && fread(frame+1,1,n-1,src)==n-1);
            assert(frame[8]==2 && frame[11]==5);
            eth_set(frame+4,1);eth_set(frame+6,++seq);
            assert(exchange_frame(frame,n,seq*16683)==12 && reply[11]==4);
            uint8_t data[512];unsigned payload=used(&up);
            assert(payload==eth_u16(frame+9) && payload<=512);
            take(&up,data,payload);assert(!memcmp(data,frame+12,payload));
            timing_collect();
        }
        fclose(src);assert(seq && timing.dc.polls==seq);
        ms=4600;dbg_poll(&wifi);
        assert(size>28 && size<sizeof wire);wire[size]=0;
        assert(strstr((char*)wire+28,"UT_DC_US "));
        printf("%s",wire+28);return 0;
    }
    wide[7]=1;wide[8]=2;wide[0]=15;eth_set(wide+9,52);
    memcpy(wide+12,q+12,48);eth_set(wide+12,50);
    p=wide+28;eth_set(p+2,36);eth_set(p+10,0);
    sum=inet_chksum(p,20);memcpy(p+10,&sum,2);
    eth_set(p+22,7808);eth_set(p+24,16);memcpy(p+28,"\\status\\",8);
    assert(exchange_frame(wide,64,2300000)==12);
    ms=2301;direct_poll(desired,2301000);
    assert(size==36 && !memcmp(wire+28,"\\status\\",8));
    mapping *m=udp_mapping(12345,ms,false);
    assert(m && m->socket->local_port==eth_u16(wire+20));
    struct pbuf *answer=pbuf_alloc(PBUF_RAW,379,PBUF_RAM);
    assert(answer);memset(answer->payload,0x5a,379);
    ms=2334;reply_udp(m,m->socket,answer,&remote,7808);
    assert(used(&down)==423);
    wide[0]=2;wide[7]++;eth_set(wide+9,0);
    assert(exchange_frame(wide,12,2340000)==436);
    assert(eth_u16(reply+9)==423 && reply[434]==0x5a && reply[435]==0);
    assert(exchange_frame(wide,12,2341000)==436 && !used(&down));
    wide[7]++;assert(exchange_frame(wide,12,2356700)==12);
    timing_collect();ms=2450;dbg_poll(&wifi);
    assert(size>28 && size<sizeof wire);wire[size]=0;
    assert(strstr((char*)wire+28,"LOBBY_US peer=192.0.2.40:7808 dc=12345 v=4 status=1 bytes=379 wire=423 chunks=1 upload=1000 net=33000 wait=6000 next=16700 total=55700"));
    if(getenv("M2W_TEST_LOG"))printf("%s",wire+28);
    wide[7]++;wide[0]=131;eth_set(wide+9,513);
    assert(!exchange_frame(wide,sizeof wide,2500000));
    wide[0]=130;eth_set(wide+9,512);
    for(unsigned i=0;i<512;i++)wide[12+i]=i;
    put(&down,wide+12,512);
    assert(exchange_frame(wide,524,2501000)==524);
    assert(!memcmp(reply+12,wide+12,512) && eth_u16(reply+9)==512);
    assert(exchange_frame(wide,524,2502000)==524 && used(&up)==512 && !used(&down));
    uint8_t probe[540]={134,0xc0,0xe0,0x80,0,1,0,5,2,2,0,5};
    assert(!exchange_frame(probe,536,2600000));
    assert(exchange_frame(probe,540,2600000)==12 && reply[11]==4);
    assert(exchange_frame(probe,540,2600001)==12 && used(&up)==1024);
    probe[539]=1;assert(!exchange_frame(probe,540,2600002));
    timing_collect();up.tail=up.head;
    probe[0]=18;probe[7]++;eth_set(probe+9,48);
    const uint8_t trailer[]={0,0,3,232,0,0,7,208,0,0,0,50,1,0,80,2};
    memcpy(probe+60,trailer,sizeof trailer);
    assert(exchange_frame(probe,76,2616700)==12 && used(&up)==48);
    assert(exchange_frame(probe,76,2616701)==12 && used(&up)==48);
    timing_collect();ms=4600;dbg_poll(&wifi);
    assert(size>28 && size<sizeof wire);wire[size]=0;
    assert(strstr((char*)wire+28,"polls=2 tx_polls=2 queued_polls=1 depth_max=1 fit=1 rejects=2 submit=1/1280/1280 busy=1/2560/2560 rx=1/64/64"));
    if(getenv("M2W_TEST_LOG"))printf("%s",wire+28);
    puts("Wide Maple transfer, bounds, retry and lobby timing passed");
    puts("BBA DHCP, ARP, UDP, TCP, timing and close passed");
}
