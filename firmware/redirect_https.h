#pragma once
#include "redirect_ca.h"
#include "redirect_list.h"
#include "redirect_cache.h"
#define RULE_HOST "shumania.ddns.net"
static const char rule_get[]=
    "GET /dnat.txt HTTP/1.0\r\nHost: " RULE_HOST "\r\nConnection: close\r\n"
    "Accept: text/plain\r\nAccept-Encoding: identity\r\n\r\n";
static struct {
    struct altcp_tls_config *config;
    struct altcp_pcb *pcb;
    ip_addr_t ip;
    char *response;
    unsigned started,stamp,wait,used,token;
    bool running,syncing,lookup,ready,done,failed;
} fetch;

static void rule_dns(const char *host,const ip_addr_t *ip,void *arg){
    if(!fetch.lookup || (uintptr_t)arg!=fetch.token)return;
    fetch.lookup=false;
    if(!ip){fetch.failed=true;return;}
    fetch.ip=*ip;fetch.ready=true;
}
static void rule_err(void *arg,err_t err){
    fetch.pcb=NULL;
    if(!fetch.done)fetch.failed=true;
}
static err_t rule_rx(void *arg,struct altcp_pcb *c,struct pbuf *p,err_t err){
    if(err!=ERR_OK)fetch.failed=true;
    if(!p){fetch.done=true;return ERR_OK;}
    if(p->tot_len>5632-fetch.used)fetch.failed=true;
    else fetch.used+=pbuf_copy_partial(p,fetch.response+fetch.used,p->tot_len,0);
    altcp_recved(c,p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}
static err_t rule_connect(void *arg,struct altcp_pcb *c,err_t err){
    if(err!=ERR_OK || loader_seen || mbedtls_ssl_get_verify_result(altcp_tls_context(c)) ||
       altcp_write(c,rule_get,sizeof(rule_get)-1,TCP_WRITE_FLAG_COPY)!=ERR_OK)
        fetch.failed=true;
    else altcp_output(c);
    return ERR_OK;
}
static void rule_finish(unsigned wait){
    if(fetch.syncing)sntp_stop();
    if(fetch.pcb){
        altcp_err(fetch.pcb,NULL);altcp_recv(fetch.pcb,NULL);
        if(!fetch.done || altcp_close(fetch.pcb)!=ERR_OK)altcp_abort(fetch.pcb);
    }
    if(fetch.config)altcp_tls_free_config(fetch.config);
    free(fetch.response);
    unsigned token=fetch.token;
    memset(&fetch,0,sizeof fetch);
    fetch.token=token;fetch.stamp=sys_now();fetch.wait=wait;
}
static void rule_https_poll(bool online_now){
    // Never contend with a Maple launch, firmware install or VPN handshake.
    if(!online_now || loader_seen || active || desired || network_up || updater.running ||
       ota.trial || ota.size || dc.syncing || dc.pcb || (vpn.busy && !vpn.ready)){
        if(fetch.running)rule_finish(2000);
        return;
    }
    unsigned now=sys_now();
    if(rule_update.sent && !rule_update.tries && now-rule_update.sent<21600000u){
        if(fetch.running)rule_finish(0);
        return; // A paired server already supplied a fresh list.
    }
    if(!fetch.running){
        if(now-fetch.stamp<fetch.wait || (patch_enabled && rule_update.pending))return;
        fetch.started=now;fetch.running=true;
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        if(!dc_clock){
            fetch.syncing=true;
            sntp_setoperatingmode(SNTP_OPMODE_POLL);
            sntp_setservername(0,"time.google.com");
            sntp_init();
        }
    }
    if(fetch.failed || now-fetch.started>=25000u){
        dbg_event("RULES_RETRY",IP_ADDR_ANY,0,0,0,0,!dc_clock?1:fetch.lookup?2:3);
        rule_finish(300000);return;
    }
    if(!dc_clock)return;
    if(fetch.syncing){sntp_stop();fetch.syncing=false;}
    if(fetch.done){
        redirect_rule rules[COMPAT_MAX]={0};
        unsigned count=rule_http(fetch.response,fetch.used,rules);
        if(count && !loader_seen && !active && !desired){
            rule_publish(rules,count);fixes.updated++;
            rule_finish(21600000u);
            rule_update.pending=false;rule_update.tries=0;rule_update.sent=sys_now();
            int saved=rule_save(rules,count);
            rule_source=saved?"https":"ram";
            dbg_event(saved?"RULES_HTTPS":"RULES_RAM",IP_ADDR_ANY,443,0,0,count,0);
        }else{
            dbg_event("RULES_INVALID",IP_ADDR_ANY,443,0,0,fetch.used,0);
            rule_finish(300000);
        }
        return;
    }
    if(fetch.pcb || fetch.lookup)return;
    if(!fetch.ready){
        fetch.lookup=true;
        err_t rc=dns_gethostbyname(RULE_HOST,&fetch.ip,rule_dns,(void*)(uintptr_t)++fetch.token);
        if(rc==ERR_INPROGRESS)return;
        fetch.lookup=false;
        if(rc!=ERR_OK){fetch.failed=true;return;}
        fetch.ready=true;
    }
    if(!direct_unicast(&fetch.ip) || compat_private(fetch.ip.addr)){fetch.failed=true;return;}
    fetch.response=malloc(5633);
    if(!fetch.response){fetch.failed=true;return;}
    fetch.config=altcp_tls_create_config_client(redirect_ca,sizeof redirect_ca);
    if(!fetch.config || !(fetch.pcb=altcp_tls_new(fetch.config,IPADDR_TYPE_V4))){
        fetch.failed=true;return;
    }
    altcp_setprio(fetch.pcb,TCP_PRIO_MIN);
    altcp_err(fetch.pcb,rule_err);altcp_recv(fetch.pcb,rule_rx);
    if(mbedtls_ssl_set_hostname(altcp_tls_context(fetch.pcb),RULE_HOST) ||
       altcp_connect(fetch.pcb,&fetch.ip,443,rule_connect)!=ERR_OK)fetch.failed=true;
}
