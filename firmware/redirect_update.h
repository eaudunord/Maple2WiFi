#pragma once
#include "mbedtls/md.h"
// Independent of catalog ABI. Never change address mappings during a session.
static struct {
    struct udp_pcb *pcb;
    uint8_t query[12];
    uint32_t sent;
    unsigned tries;
    bool pending;
} rule_update;
static void rules_recv(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *addr,u16_t port){
    uint8_t buf[44+11*COMPAT_MAX],tag[32];
    unsigned len=p->tot_len;
    bool valid=rule_update.pending && !active && !network_up && patch_enabled &&
        port==DBG_PORT && ip_addr_cmp(addr,&patch_host) && len>=55 && len<=sizeof buf &&
        !((len-44)%11) && pbuf_copy_partial(p,buf,len,0)==len;
    pbuf_free(p);
    if(!valid || memcmp(buf,"RSP1",4) || memcmp(buf+4,rule_update.query+4,8))return;
    if(mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),update_key,32,
        buf,len-32,tag))return;
    unsigned diff=0;
    for(unsigned j=0;j<32;j++)diff|=tag[j]^buf[len-32+j];
    if(diff)return;
    unsigned count=(len-44)/11;
    redirect_rule next[COMPAT_MAX];
    for(unsigned i=0;i<count;i++){
        uint8_t *r=buf+12+i*11;
        uint32_t from=ipf__get32(r),to=ipf__get32(r+4);
        unsigned port=r[8]*256u+r[9], proto=r[10];
        if(!port || (proto!=6 && proto!=17) || !from || !to || from==to ||
           to>>24==127 || to>>24>=224 || to>>16==0xa9fe || !(to>>24))return;
        next[i]=(redirect_rule){from,to,port,proto};
    }
    rule_publish(next,count);
    rule_source="paired";
    fixes.updated++;
    rule_update.pending=false;
    rule_update.tries=0;
    rule_update.sent=sys_now();
}
static void rules_poll(struct netif *sta,bool online_now){
    if(active && !rule_update.pcb)return;
    uint32_t now=sys_now();
    if(rule_update.pcb && (!rule_update.pending || now-rule_update.sent>=1500 || active || !online_now)){
        udp_remove(rule_update.pcb);rule_update.pcb=NULL;rule_update.pending=false;
    }
    if(!patch_enabled || !online_now || !sta || active || network_up || updater.running || rule_update.pcb ||
       (rule_update.sent && now-rule_update.sent<(rule_update.tries?rule_update.tries<4?2500u:60000u:21600000u)) ||
       ip_addr_isany(&patch_host) || !ip4_addr_net_eq(&patch_host,netif_ip4_addr(sta),netif_ip4_netmask(sta)) ||
       ip4_addr_isbroadcast(&patch_host,sta))return;
    rule_update.sent=now;rule_update.tries++;
    rule_update.pcb=udp_new();
    if(!rule_update.pcb)return;
    udp_bind_netif(rule_update.pcb,sta);rule_update.pcb->ttl=1;
    udp_recv(rule_update.pcb,rules_recv,NULL);
    memcpy(rule_update.query,"RUL1",4);
    uint64_t nonce=get_rand_64();
    memcpy(rule_update.query+4,&nonce,8);
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,12,PBUF_RAM);
    if(!p)return;
    memcpy(p->payload,rule_update.query,12);
    rule_update.pending=true;
    udp_sendto_if(rule_update.pcb,p,&patch_host,DBG_PORT,sta);
    pbuf_free(p);
}
