/* Offline NetLink peer. Endpoint and generation come from the matcher and
 * socket owner. The legacy wire format carries no session identifier. */
#pragma once
#include "netlink_wire.h"
typedef struct {
    uint32_t token,ip,last_rx,last_ping;
    unsigned port;
    nl_rx rx;
    nl_tx tx;
} nl_peer;

static void nl_bind(nl_peer *p,uint32_t token,uint32_t ip,unsigned port,uint32_t now){
    *p=(nl_peer){0};
    if(token && ip && port && port<=65535){
        p->token=token;p->ip=ip;p->port=port;p->last_rx=p->last_ping=now;
    }
}
/* Return a fixed message to the matched endpoint only. On timeout
 * discard both histories and require a fresh match. */
static const char *nl_tick(nl_peer *p,uint32_t now){
    if(!p->token)return NULL;
    if(now-p->last_rx>=10000u){*p=(nl_peer){0};return NULL;}
    if(now-p->last_ping<1000u)return NULL;
    p->last_ping=now;
    return "PING_SHIRO";
}
static int nl_input(nl_peer *p,uint32_t token,uint32_t ip,unsigned port,uint32_t now,
                    const uint8_t *data,unsigned n,uint8_t *dst,unsigned space,const char **control){
    *control=NULL;
    if(!p->token || token!=p->token || ip!=p->ip || port!=p->port)return NL_BAD;
    if(n==10 && (!memcmp(data,"PING_SHIRO",10) || !memcmp(data,"PONG_SHIRO",10) ||
                  !memcmp(data,"OPEN_SHIRO",10))){
        if(data[1]=='I')*control="PONG_SHIRO";
        p->last_rx=now;
        return 0;
    }
    int got=nl_receive(&p->rx,data,n,dst,space);
    if(got>0)p->last_rx=now;
    return got;
}
