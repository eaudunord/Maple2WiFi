#pragma once
// Like DreamPi, query myip.opendns.com at the resolver that owns the answer.
// Do not replace lwIP DNS settings or expose this query to the console.
static struct {
    struct udp_pcb *pcb;
    unsigned tries,sent;
    uint8_t query[34];
} wan;
static void wan_clear(void){
    if(wan.pcb)udp_remove(wan.pcb);
    memset(&wan,0,sizeof wan);
    daytona_wan.addr=fixes.wan=0;
}
static void wan_reply(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *src,u16_t port){
    uint8_t data[50];
    unsigned n=pbuf_copy_partial(p,data,sizeof data,0);
    pbuf_free(p);
    if(n!=sizeof data || src->addr!=lwip_htonl(0xd043dedeu) || port!=53 ||
       memcmp(data,wan.query,2) || (data[2]&0xfa)!=0x80 || (data[3]&15) ||
       memcmp(data+4,"\0\1\0\1",4) || memcmp(data+12,wan.query+12,22) ||
       memcmp(data+34,"\xc0\x0c\0\1\0\1",6) || data[44] || data[45]!=4)return;
    uint32_t ip;
    memcpy(&ip,data+46,4);
    if(!data[46] || data[46]==127 || data[46]>=224 || compat_private(ip) ||
       lwip_ntohl(ip)>>22==0x191 || lwip_ntohl(ip)>>16==0xa9fe)return;
    daytona_wan.addr=ip;fixes.wan=1;
}
static void wan_poll(struct netif *sta){
    unsigned now=sys_now();
    if(wan.pcb && (fixes.wan || now-wan.sent>=2000)){
        udp_remove(wan.pcb);wan.pcb=NULL;
        if(fixes.wan || wan.tries==3)
            dbg_event(fixes.wan?"WAN_FOUND":"WAN_UNKNOWN",IP_ADDR_ANY,0,0,0,0,0);
    }
    if(fixes.wan || wan.tries>=3 || wan.pcb || (wan.tries && now-wan.sent<3000))return;
    wan.tries++;wan.sent=now;
    wan.pcb=udp_new();
    if(!wan.pcb)return;
    ip_addr_t server;
    IP4_ADDR(&server,208,67,222,222);
    udp_bind_netif(wan.pcb,sta);
    udp_recv(wan.pcb,wan_reply,NULL);
    uint16_t id=get_rand_32();
    memcpy(wan.query,&id,2);
    memcpy(wan.query+2,"\1\0\0\1\0\0\0\0\0\0\4myip\7opendns\3com\0\0\1\0\1",32);
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,sizeof wan.query,PBUF_RAM);
    if(!p)return;
    memcpy(p->payload,wan.query,sizeof wan.query);
    udp_sendto_if(wan.pcb,p,&server,53,sta);
    pbuf_free(p);
}
