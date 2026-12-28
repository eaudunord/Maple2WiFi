// Direct-mode presence. Only hash A queries submitted by the console.
#pragma once
#include "dc_profile.h"
#include "mbedtls/sha256.h"
#ifndef DCNOW_HOST_TEST
#include "lwip/altcp_tls.h"
#include "lwip/altcp_tcp.h"
#include "lwip/apps/sntp.h"
#include "lwip/dns.h"
#include "mbedtls/ssl.h"
#include <sys/time.h>
#include "gts_root.h"
mbedtls_ms_time_t mbedtls_ms_time(void){return time_us_64()/1000;}
#endif
#define DC_HOST "dcnow-2016.appspot.com"

static bool dc_enabled,dc_clock;
static const char *dc_status="DCNOW WAITING";
static struct {
    struct altcp_tls_config *tls;
    struct altcp_pcb *pcb;
    unsigned session,shared,pending,code;
    uint32_t last,started,delay,backoff,lookup_id;
    bool lookup,ready,finished,sent_query;
    ip_addr_t ip;
    char hash[65],query[65],request[768],reply[4096],username[33],email_hash[33];
    enum dc_action action;
    struct dc_form form;
    bool profile_checked;
    unsigned used;
} dc;
void dc_set_time(unsigned seconds){
    struct timeval tv={.tv_sec=seconds};
    if(seconds>=1704067200u && !settimeofday(&tv,NULL)){
        if(!dc_clock)dbg_event("DC_CLOCK",IP_ADDR_ANY,123,0,0,0,0);
        dc_clock=true;
    }
}
static void dc_hash(const char *s,char out[65]){
    static const char hex[]="0123456789abcdef";
    unsigned char digest[32];
    if(mbedtls_sha256((const unsigned char*)s,strlen(s),digest,0)){out[0]=0;return;}
    for(unsigned i=0;i<32;i++){
        out[2*i]=hex[digest[i]>>4];out[2*i+1]=hex[digest[i]&15];
    }
    out[64]=0;
}
static void dc_query(const uint8_t *p,unsigned n){
    if(!dc_enabled || !network_up || n<17 || (p[2]&0xf8) || p[4] || p[5]!=1)return;
    char name[254];
    unsigned j=0,i=12;
    while(i<n && p[i]){
        unsigned k=p[i++];
        if(k>63 || i+k>n || j+k+(j!=0)>=sizeof(name))return;
        if(j)name[j++]='.';
        while(k--){
            unsigned c=p[i++];
            if(c<33 || c>126)return;
            name[j++]=(char)c;
        }
    }
    if(!j || i+5>n || memcmp(p+i,"\0\0\1\0\1",5))return;
    name[j]=0;
    if(strstr(name,"appspot"))return;
    unsigned bit=strstr(name,"gameloft")?1:strstr(name,"onsen0.overworks.isao.net")?2:0;
    if(bit & dc.shared){dc.query[0]=0;dc.pending=0;return;}
    dc.pending=bit;
    dc_hash(name,dc.query);
}
#ifndef DCNOW_HOST_TEST
static void dc_dns(const char *host,const ip_addr_t *ip,void *arg){
    if(!dc.lookup || (uintptr_t)arg!=dc.lookup_id)return;
    dc.lookup=false;
    if(ip && dc.session){dc.ip=*ip;dc.ready=true;}
    else {dc_status="DCNOW DNS FAILED";dc.finished=true;}
}
static void dc_error(void *arg,err_t error){
    dc.pcb=NULL;
    dc.code=0;
    dc.finished=true;
}
static err_t dc_recv(void *arg,struct altcp_pcb *c,struct pbuf *p,err_t err){
    if(!p){if(err!=ERR_OK)dc.code=0;dc.finished=true;return ERR_OK;}
    dc.used+=pbuf_copy_partial(p,dc.reply+dc.used,sizeof(dc.reply)-1-dc.used,0);
    dc.reply[dc.used]=0;
    altcp_recved(c,p->tot_len);
    pbuf_free(p);
    if(err!=ERR_OK || dc.used==sizeof(dc.reply)-1){dc.code=0;dc.finished=true;return ERR_OK;}
    if(dc.used>=13 && strstr(dc.reply,"\r\n")){
        if(!strncmp(dc.reply,"HTTP/1.",7) && dc.reply[8]==' ' && isdigit((unsigned char)dc.reply[9]) &&
           isdigit((unsigned char)dc.reply[10]) && isdigit((unsigned char)dc.reply[11]) &&
           (dc.reply[12]==' ' || dc.reply[12]=='\r'))
            dc.code=atoi(dc.reply+9);
        if(dc.action==HEARTBEAT)dc.finished=true;
    }
    return ERR_OK;
}
#endif
static err_t dc_connected(void *arg,struct altcp_pcb *c,err_t err){
    if(err!=ERR_OK || !dc.session){dc.finished=true;return ERR_OK;}
    int len=dc.action!=HEARTBEAT?
        dc_profile_request(dc.request,sizeof(dc.request),dc.hash,dc.username,&dc.form,dc.action==SET_NAME):
        snprintf(dc.request,sizeof(dc.request),
        "POST /api/update/%s/ HTTP/1.1\r\nHost: " DC_HOST "\r\n"
        "User-Agent: Mozilla/4.0 (compatible; MSIE 5.5; Windows NT), Dreamcast Now\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\nConnection: close\r\n"
        "Content-Length: %u\r\n\r\n%s%s",dc.hash,dc.query[0]?74u:0u,
        dc.query[0]?"dns_query=":"",dc.query);
    if(len<=0 || (unsigned)len>=sizeof(dc.request) ||
       altcp_write(c,dc.request,len,TCP_WRITE_FLAG_COPY)!=ERR_OK)dc.finished=true;
    else{
        altcp_output(c);
        if(dc.action!=HEARTBEAT)return ERR_OK;
        dc.sent_query=dc.query[0]!=0;
        dc.shared|=dc.pending;
        if(dc.pending){dc.pending=0;dc.query[0]=0;}
    }
    return ERR_OK;
}
static void dc_close(void){
    if(!dc.pcb)return;
    struct altcp_pcb *c=dc.pcb;
    dc.pcb=NULL;
    altcp_err(c,NULL);altcp_recv(c,NULL);
    if(!dc.code || altcp_close(c)!=ERR_OK)altcp_abort(c);
}
static void dc_poll(bool wifi,unsigned session){
    if(!dc_enabled)return;
    static bool syncing;
    if(wifi && session && !syncing){
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        sntp_setoperatingmode(SNTP_OPMODE_POLL);
        sntp_setservername(0,"time.google.com");sntp_init();syncing=true;
    }
    if((!wifi || !session) && syncing){sntp_stop();syncing=false;}
    uint32_t now=sys_now();
    if(session!=dc.session){
        // A redial must not erase either the normal interval or a failure delay.
        if(dc.pcb || dc.lookup || dc.ready || dc.finished){
            dc.last=now;
            if(dc.delay<15000u)dc.delay=15000u;
        }
        dc_close();
        dc.action=HEARTBEAT;
        // A DNS query can arrive in the same PPP batch as IPCP completion.
        if(!session || dc.session){dc.query[0]=0;dc.pending=0;}
        dc.session=session;dc.shared=0;
        dbg_event(session?"DC_START":"DC_STOP",IP_ADDR_ANY,0,0,0,0,dc_clock);
        dc.lookup=dc.ready=dc.finished=false;
        dc_status="DCNOW WAITING";
    }
    if(!session || !wifi || !dc_clock || strlen(dc.hash)!=64)return;
    if(dc.finished || ((dc.pcb || dc.lookup) && now-dc.started>=15000u)){
        bool complete=dc.finished && dc.pcb && dc.used<sizeof(dc.reply)-1;
        bool ok=complete && dc.code>=200 && dc.code<300;
        if(dc.action==SET_NAME && complete && (dc.code==302 || dc.code==303))ok=true;
        dc_close();
        dc.lookup=dc.finished=dc.ready=false;
        enum dc_action action=dc.action;
        dc.action=HEARTBEAT;
        if(action==HEARTBEAT){
            dbg_event("DCNOW",&dc.ip,443,0,0,dc.sent_query?74:0,dc.code);
            dc_status=ok?"DCNOW ONLINE":"DCNOW UPDATE FAILED";
            if(ok && dc.username[0] && !dc.profile_checked){
                // Never write an existing name. Only one profile attempt per boot,
                // even if a write times out after being accepted by the server.
                dc.profile_checked=true;
                dc.action=LOOKUP;
            }
        }else{
            dbg_event("DC_PROFILE",&dc.ip,80,0,0,action,dc.code);
            if(ok && action==SET_NAME)dc.action=VERIFY_NAME;
            else if(ok && dc.code==200){
                enum dc_result result=dc_parse(dc.reply,dc.hash,&dc.form);
                if(action==LOOKUP && result==EMPTY_NAME){
                    if(!dc.form.email[0] || !strcmp(dc.form.email,"d41d8cd98f00b204e9800998ecf8427e"))
                        strcpy(dc.form.email,dc.email_hash);
                    dc.action=SET_NAME;
                }
                else dc_status=result==HAS_NAME?"DCNOW NAME PRESENT":"DCNOW CHECK NAME";
            }
        }
        dc.last=now;
        if(!ok){
            dc.backoff=dc.backoff?dc.backoff*2:30000u;
            if(dc.backoff>300000u)dc.backoff=300000u;
        }else dc.backoff=0;
        dc.delay=dc.backoff?dc.backoff:15000u;
        return;
    }
    if(dc.pcb || dc.lookup)return;
    if(!dc.ready){
        if(dc.action==HEARTBEAT && now-dc.last<dc.delay)return;
        dc_status=dc.action==HEARTBEAT?"DCNOW CONNECTING":"DCNOW PROFILE";
        dc.started=now;dc.code=dc.used=0;
        dc.sent_query=false;
        if(!++dc.lookup_id)dc.lookup_id++;
        err_t rc=dns_gethostbyname(dc.action==HEARTBEAT?DC_HOST:PROFILE_HOST,&dc.ip,dc_dns,(void*)(uintptr_t)dc.lookup_id);
        if(rc==ERR_INPROGRESS){dc.lookup=true;return;}
        if(rc!=ERR_OK){dc_status="DCNOW DNS FAILED";dc.finished=true;return;}
    }
    dc.ready=false;dc.started=now;dc.code=dc.used=0;
    bool tls=dc.action==HEARTBEAT;
    if(tls && !dc.tls)dc.tls=altcp_tls_create_config_client(dc_root,sizeof(dc_root));
    dc.pcb=tls?(dc.tls?altcp_tls_new(dc.tls,IPADDR_TYPE_V4):NULL):altcp_tcp_new_ip_type(IPADDR_TYPE_V4);
    if(!dc.pcb){
        dc_status="DCNOW TLS INIT ERROR";dc.finished=true;return;
    }
    altcp_err(dc.pcb,dc_error);
    altcp_recv(dc.pcb,dc_recv);
    if((tls && mbedtls_ssl_set_hostname(altcp_tls_context(dc.pcb),DC_HOST)) ||
       altcp_connect(dc.pcb,&dc.ip,tls?443:80,dc_connected)!=ERR_OK)dc.finished=true;
}
