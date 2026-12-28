// Transparent dial routes use the same TCP flow control as the Pi bridge.
// Once connected only Maple CLOSE, link loss or TCP EOF ends binary mode.
#pragma once
#include "lwip/dns.h"
#include "stream.h"
enum { T_IDLE,T_LOOKUP,T_CONNECT,T_DATA,T_LOST };
static struct {
    struct tcp_pcb *pcb;
    unsigned state,generation;
    uint32_t start;
    ip_addr_t target;
} tunnel;
#define RALLY_PORT 21330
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
    return stream_receive(b);
}
static err_t tunnel_connected(void *ctx,struct tcp_pcb *p,err_t err){
    tcp_nagle_disable(p);
    tunnel.state=T_DATA;
    answer("CONNECT " MODEM_RATE "\r\n");
    dbg_event("RAW_CONNECTED",&tunnel.target,RALLY_PORT,0,0,0,0);
    return ERR_OK;
}
static void tunnel_resolved(const char *name,const ip_addr_t *addr,void *tag){
    if(tunnel.state!=T_LOOKUP || (uintptr_t)tag!=tunnel.generation)return;
    if(!addr || !(tunnel.pcb=tcp_new())){tunnel.state=T_LOST;return;}
    tunnel.target=*addr;
    tunnel.state=T_CONNECT;
    tcp_recv(tunnel.pcb,tunnel_receive);tcp_err(tunnel.pcb,tunnel_error);
#ifdef M2W_SPLIT
    if(!game_live() || !direct_unicast(addr) || tcp_bind(tunnel.pcb,&game_ip,0)!=ERR_OK){
        tcp_abort(tunnel.pcb);return;
    }
#endif
    if(tcp_connect(tunnel.pcb,addr,RALLY_PORT,tunnel_connected)!=ERR_OK)
        tcp_abort(tunnel.pcb);
}
static void tunnel_dial(uint32_t now){
    tunnel.start=now;tunnel.state=T_LOOKUP;carrier_lost=false;
    void *tag=(void*)(uintptr_t)++tunnel.generation;
    ip_addr_t addr;
    if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
    err_t rc=dns_gethostbyname("shumania.ddns.net",&addr,tunnel_resolved,tag);
    if(rc!=ERR_INPROGRESS)tunnel_resolved(NULL,rc==ERR_OK?&addr:NULL,tag);
}
static void tunnel_poll(uint32_t now){
    if(tunnel.state==T_DATA){stream_pump(tunnel.pcb);return;}
    if(tunnel.state==T_LOST || now-tunnel.start>=10000000u){
        dbg_event("RAW_LOST",&tunnel.target,RALLY_PORT,0,0,used(&up),tunnel.state);
        tunnel_stop();
        up.tail=up.head; // never parse the aborted binary tail as Hayes commands
        carrier_lost=true;answer("NO CARRIER\r\n");
    }
}
