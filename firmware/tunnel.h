// Transparent dial routes use the shared TCP stream flow control.
// Once connected only Maple CLOSE, link loss or TCP EOF ends binary mode.
#pragma once
#include "lwip/dns.h"
#include "stream.h"
static bool dcnet_enabled;
#ifdef M2W_DCNET_REGIONS
#include "dcnet_regions.h"
#endif
enum { T_IDLE,T_LOOKUP,T_CONNECT,T_DATA,T_LOST };
static struct {
    struct tcp_pcb *pcb;
    unsigned state,generation;
    bool dcnet,marker,tap,boundary;
    uint32_t candidate;
    uint16_t port;
    uint32_t start;
    ip_addr_t target;
} tunnel;
#define RALLY_PORT 21330
#include "dcnet_transport.h"
static bool rally_number(const char *s){
    if(*s++!='D')return false;
    while(*s==' ')s++;
    if(*s=='T'||*s=='P')s++;
    const char *digits="0352002700";
    for(;*s;s++){
        if(*s==' ' || *s=='-' || *s==',' || *s=='(' || *s==')')continue;
        if(*s!=*digits)return false;
        digits++;
    }
    return !*digits;
}
static void tunnel_stop(void){
    struct tcp_pcb *p=tunnel.pcb;
    if(p){
        tcp_err(p,NULL);tcp_recv(p,NULL);
        if(tunnel.state!=T_DATA || tcp_close(p)!=ERR_OK)tcp_abort(p);
    }
    tunnel.pcb=NULL;tunnel.state=T_IDLE;uncredited=0;
}
static void tunnel_error(void *ctx,err_t err){
    tunnel.pcb=NULL;tunnel.state=T_LOST;
}
static err_t tunnel_receive(void *ctx,struct tcp_pcb *p,struct pbuf *b,err_t err){
    if(!b){tcp_abort(p);return ERR_ABRT;}
#ifdef M2W_BBA
    if(tunnel.tap)return tap_receive(p,b);
#endif
    if(!tunnel.dcnet || tunnel.port!=7656)return stream_receive(b);
    // Special PPP endpoint can omit a leading flag after a frame end.
    // Count extra bytes exactly before committing the pbuf for retry safety.
    unsigned need=b->tot_len;
    bool start=tunnel.marker;
    for(struct pbuf *q=b;q;q=q->next){
        const uint8_t *bytes=q->payload;
        for(unsigned i=0;i<q->len;i++){
            if(start && bytes[i]!=0x7e)need++;
            start=bytes[i]==0x7e && !start;
        }
    }
    if(need>CAP-used(&down)){stream_rx_busy++;return ERR_MEM;}
    unsigned head=down.head;
    for(struct pbuf *q=b;q;q=q->next){
        const uint8_t *bytes=q->payload;
        for(unsigned i=0;i<q->len;i++){
            uint8_t c=bytes[i];
            if(tunnel.marker && c!=0x7e)down.data[head++&(CAP-1)]=0x7e;
            tunnel.marker=c==0x7e && !tunnel.marker;
            down.data[head++&(CAP-1)]=c;
        }
    }
    down.head=head;
    uncredited+=b->tot_len;pbuf_free(b);return ERR_OK;
}
static err_t tunnel_connected(void *ctx,struct tcp_pcb *p,err_t err){
    tcp_nagle_disable(p);
    tunnel.state=T_DATA;
#ifdef M2W_BBA
    if(tunnel.tap){
        static const uint8_t hello[]={6,0,'D','C','N','E','T',1};
        if(tcp_write(p,hello,sizeof hello,TCP_WRITE_FLAG_COPY)!=ERR_OK){
            tcp_abort(p);return ERR_ABRT;
        }
        tcp_output(p);
    }else
#endif
    answer("CONNECT " MODEM_RATE "\r\n");
    dbg_event(tunnel.dcnet?"DCNET_CONNECTED":"RAW_CONNECTED",&tunnel.target,tunnel.port,0,0,0,0);
    return ERR_OK;
}
static void tunnel_resolved(const char *name,const ip_addr_t *addr,void *tag){
    if(tunnel.state!=T_LOOKUP || (uintptr_t)tag!=tunnel.generation)return;
    if(!addr || !(tunnel.pcb=tcp_new())){tunnel.state=T_LOST;return;}
    tunnel.target=*addr;
    tunnel.state=T_CONNECT;
    tcp_recv(tunnel.pcb,tunnel_receive);tcp_err(tunnel.pcb,tunnel_error);
#ifdef M2W_SPLIT
    if(!direct_unicast(addr) || (!tunnel.dcnet && (!game_live() || tcp_bind(tunnel.pcb,&game_ip,0)!=ERR_OK))){
        tcp_abort(tunnel.pcb);return;
    }
#endif
    if(!tunnel.port)tunnel.port=RALLY_PORT;
    if(tcp_connect(tunnel.pcb,addr,tunnel.port,tunnel_connected)!=ERR_OK)
        tcp_abort(tunnel.pcb);
}
static void tunnel_dial(uint32_t now,const char *number){
    tunnel.dcnet=dcnet_enabled;tunnel.tap=number==NULL;
    tunnel.marker=true;tunnel.boundary=false;tunnel.candidate=0;escape_ack=false;
    tunnel.port=tunnel.tap?7655:tunnel.dcnet?dcnet_modem_port(number):RALLY_PORT;
#ifdef M2W_BBA
    tap_used=0;
    memset(&tap_trace,0,sizeof tap_trace);
#endif
    tunnel.start=now;tunnel.state=T_LOOKUP;carrier_lost=false;
    void *tag=(void*)(uintptr_t)++tunnel.generation;
#ifdef M2W_DCNET_REGIONS
    if(tunnel.dcnet && regions.best){
        tunnel_resolved(NULL,&regions.best->ip,tag);
        return;
    }
#endif
    ip_addr_t addr;
    if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
    err_t rc=dns_gethostbyname(tunnel.dcnet?"dcnet.flyca.st":"shumania.ddns.net",&addr,tunnel_resolved,tag);
    if(rc!=ERR_INPROGRESS)tunnel_resolved(NULL,rc==ERR_OK?&addr:NULL,tag);
}
static void tunnel_poll(uint32_t now){
    if(tunnel.state==T_DATA){
#ifdef M2W_BBA
        if(tunnel.tap){tap_pump();return;}
#endif
        if(tunnel.dcnet)dcnet_serial(now);
        else stream_pump(tunnel.pcb);
        return;
    }
    if(tunnel.state==T_LOST || now-tunnel.start>=10000000u){
        dbg_event(tunnel.dcnet?"DCNET_LOST":"RAW_LOST",&tunnel.target,tunnel.port,0,0,used(&up),tunnel.state);
        bool tap=tunnel.tap;
        tunnel_stop();
        if(tap){up.tail=up.head;disconnect_session(active);return;}
        up.tail=up.head; // never parse the aborted binary tail as Hayes commands
        modem_idle=carrier_lost=true;answer("NO CARRIER\r\n");
    }
}
