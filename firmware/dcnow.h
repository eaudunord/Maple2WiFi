// Direct-mode presence. Only hash A queries submitted by the console.
#pragma once
#include "dc_profile.h"
#include "dc_identity.h"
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
    unsigned used,up_mark,down_mark;
    uint32_t activity;
    bool waiting,connected,syncing;
    bool reusable,parked,retire,matched;
    unsigned opened,reused,handshake_ms;
    unsigned gate;
    uint32_t gate_start;
    bool preparing,qualified,first_send;
    struct altcp_pcb *saved;
    ip_addr_t saved_ip;
    const dc_game *game;
    char candidate[254];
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
    if(!strcasecmp(name,"master.gamespy.com"))
        dbg_event("DC_DNS_GAMESPY",IP_ADDR_ANY,53,0,0,0,0);
    if(dc.game){
        // A matching lookup wins over later queries such as server lists.
        // Keep the legacy fallback on other versions until a match arrives.
        if(!dc.game->hostname || dc.matched)return;
        if(!strcasecmp(name,dc.game->hostname))dc.matched=true;
    }
    if(strstr(name,"appspot"))return;
    unsigned bit=strstr(name,"gameloft")?1:strstr(name,"onsen0.overworks.isao.net")?2:0;
    if(bit & dc.shared)return;
    dc.pending=bit;
    // Coalesce lookups. Never run SHA on the game forwarding path.
    memcpy(dc.candidate,name,j+1);
}
static void dc_digest(void){
    if(!dc.candidate[0])return;
    if(dc.game){
        if(!dc.game->hostname){
            dc.candidate[0]=0;dc.pending=0;return;
        }
        dc.matched=!strcasecmp(dc.candidate,dc.game->hostname);
    }
    dc_hash(dc.candidate,dc.query);
    if(dc.matched)dbg_event("DC_DNS_MATCH",IP_ADDR_ANY,53,0,0,0,0);
    memset(dc.candidate,0,sizeof dc.candidate);
}
// Only reuse a complete, explicitly framed HTTP/1.1 response. A server
// requesting close, a proxy or an unsupported encoding gets a fresh socket.
static int dc_frame(const char *data,unsigned used){
    const char *end=strstr(data,"\r\n\r\n");
    if(!end)return 0;
    if(strncmp(data,"HTTP/1.1 200 ",13))return -1;
    const char *line=strstr(data,"\r\n");
    int length=-1;
    while(line<end){
        line+=2;
        const char *next=strstr(line,"\r\n");
        if(!next || next>end || *line==' ' || *line=='\t')return -1;
        if(!strncasecmp(line,"Transfer-Encoding:",18))return -1;
        if(!strncasecmp(line,"Connection:",11)){
            const char *value=line+11;
            while(value<next && (*value==' ' || *value=='\t'))value++;
            if(next-value!=10 || strncasecmp(value,"keep-alive",10))return -1;
        }
        if(!strncasecmp(line,"Content-Length:",15)){
            if(length>=0)return -1;
            const char *v=line+15;
            while(v<next && (*v==' ' || *v=='\t'))v++;
            if(v==next)return -1;
            length=0;
            while(v<next){
                if(*v<'0'||*v>'9')return -1;
                length=length*10+(*v++-'0');
                if(length>4095)return -1;
            }
        }
        line=next;
    }
    if(length<0)return -1;
    unsigned total=(unsigned)(end-data)+4+length;
    return total==used?1:total>used?0:-1;
}
#ifndef DCNOW_HOST_TEST
// Only offer a ticket at the next dial / Ethernet setup. No game identifiers
// or presence state are carried over. Tickets are RAM-only and host-specific.
static struct altcp_tls_session dc_ticket;
static bool dc_ticket_valid;
static uint32_t dc_ticket_at;
static void dc_forget_ticket(void){
    if(dc_ticket_valid)altcp_tls_free_session(&dc_ticket);
    dc_ticket_valid=false;
}
static void dc_dns(const char *host,const ip_addr_t *ip,void *arg){
    if(!dc.lookup || (uintptr_t)arg!=dc.lookup_id)return;
    dc.lookup=false;
    if(ip && dc.session){dc.ip=*ip;dc.ready=true;}
    else {dc_status="DCNOW DNS FAILED";dc.finished=true;}
}
static void dc_error(void *arg,err_t error){
    dc.pcb=NULL;
    if(dc.parked){dc.parked=dc.reusable=false;return;}
    dc.code=0;
    dc.finished=true;
}
static err_t dc_recv(void *arg,struct altcp_pcb *c,struct pbuf *p,err_t err){
    if(dc.parked){
        if(p){altcp_recved(c,p->tot_len);pbuf_free(p);}
        dc.retire=true;return ERR_OK;
    }
    if(!p){dc.reusable=false;if(err!=ERR_OK)dc.code=0;dc.finished=true;return ERR_OK;}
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
        if(dc.action==HEARTBEAT){
            int framed=dc_frame(dc.reply,dc.used);
            dc.reusable=framed==1;
            dc.finished=framed!=0;
        }
    }
    return ERR_OK;
}
#endif
static err_t dc_connected(void *arg,struct altcp_pcb *c,err_t err){
    if(err!=ERR_OK || !dc.session){dc.finished=true;return ERR_OK;}
    if(dc.action==HEARTBEAT){
        dc.opened++;dc.handshake_ms=sys_now()-dc.started;
        dbg_event("DC_TLS_OPEN",&dc.ip,443,dc.opened,dc.reused,dc.handshake_ms,0);
#ifndef DCNOW_HOST_TEST
        dc_forget_ticket();
        altcp_tls_init_session(&dc_ticket);
        if(altcp_tls_get_session(c,&dc_ticket)==ERR_OK){
            dc_ticket_at=sys_now();dc_ticket_valid=true;
        }else altcp_tls_free_session(&dc_ticket);
#endif
    }
    dc.connected=true;
    return ERR_OK;
}
static void dc_submit(struct altcp_pcb *c){
    if(dc.action==HEARTBEAT)dc_digest();
    int len=dc.action!=HEARTBEAT?
        dc_profile_request(dc.request,sizeof(dc.request),dc.hash,dc.username,&dc.form,dc.action==SET_NAME):
        snprintf(dc.request,sizeof(dc.request),
        "POST /api/update/%s/ HTTP/1.1\r\nHost: " DC_HOST "\r\n"
        "User-Agent: Mozilla/4.0 (compatible; MSIE 5.5; Windows NT), Dreamcast Now\r\n"
        "Content-Type: application/x-www-form-urlencoded\r\nConnection: keep-alive\r\n"
        "Content-Length: %u\r\n\r\n%s%s",dc.hash,dc.query[0]?74u:0u,
        dc.query[0]?"dns_query=":"",dc.query);
    if(len<=0 || (unsigned)len>=sizeof(dc.request) ||
       altcp_write(c,dc.request,len,TCP_WRITE_FLAG_COPY)!=ERR_OK)dc.finished=true;
    else{
        altcp_output(c);
        if(dc.action!=HEARTBEAT)return;
        dc.sent_query=dc.query[0]!=0;
        dc.shared|=dc.pending;
        if(dc.pending){dc.pending=0;dc.query[0]=0;}
    }
}
static void dc_close(void){
    dc.connected=dc.parked=dc.retire=dc.reusable=false;
    if(!dc.pcb)return;
    struct altcp_pcb *c=dc.pcb;
    dc.pcb=NULL;
    altcp_err(c,NULL);altcp_recv(c,NULL);
    if(!dc.code || altcp_close(c)!=ERR_OK)altcp_abort(c);
}
// A single attempt per connection. Leave the first Ethernet frame in the
// Maple ring or the modem in command mode while the normal main loop runs.
#define DC_QUIET_MS 250u
#define DC_SETUP_MS 2500u
static bool dc_hold(unsigned session){
    if(!dc_enabled || !dc.hash[0] || !session)return false;
    if(dc.gate!=session){
        dc.gate=session;dc.gate_start=sys_now();
        dc.preparing=true;dc.qualified=false;
        dbg_event("DC_SETUP",IP_ADDR_ANY,0,session,0,0,0);
    }
    return dc.preparing;
}
static void dc_traffic(unsigned session){
    if(dc_enabled && session && session==dc.gate && !dc.preparing && !dc.qualified){
        dc.qualified=true;
        dbg_event("DC_TRAFFIC",IP_ADDR_ANY,0,session,0,0,0);
    }
}
// A one-time HTTP profile check must not evict the warm HTTPS socket.
static void dc_drop_saved(void){
    if(!dc.saved)return;
    struct altcp_pcb *c=dc.saved;
    dc.saved=NULL;
    altcp_err(c,NULL);altcp_recv(c,NULL);
    if(altcp_close(c)!=ERR_OK)altcp_abort(c);
}
#ifndef DCNOW_HOST_TEST
static void dc_saved_error(void *arg,err_t err){dc.saved=NULL;}
static err_t dc_saved_recv(void *arg,struct altcp_pcb *c,struct pbuf *p,err_t err){
    if(p)pbuf_free(p);
    dc.saved=NULL;altcp_err(c,NULL);altcp_recv(c,NULL);
    altcp_abort(c);return ERR_ABRT;
}
#endif
static void dc_save_tls(void){
    dc.saved=dc.pcb;dc.saved_ip=dc.ip;dc.pcb=NULL;
    altcp_err(dc.saved,dc_saved_error);altcp_recv(dc.saved,dc_saved_recv);
    dc.parked=dc.reusable=false;
}
static void dc_restore_tls(void){
    if(!dc.saved)return;
    dc.pcb=dc.saved;dc.saved=NULL;dc.ip=dc.saved_ip;
    altcp_err(dc.pcb,dc_error);altcp_recv(dc.pcb,dc_recv);
    dc.parked=dc.reusable=true;
}
static void dc_release(uint32_t now,bool ok){
    dc.preparing=false;
    if(!ok){
        dc_close();dc.lookup=dc.ready=dc.finished=false;
        dc_status="DCNOW SKIPPED";
    }else{
        dc.connected=false;dc.parked=true;dc.first_send=true;dc_status="DCNOW READY";
    }
    dbg_event(ok?"DC_READY":"DC_BYPASS",IP_ADDR_ANY,0,dc.gate,0,now-dc.gate_start,0);
}
// Start only the clock at link-up. The redirect updater can own lwIP's
// single SNTP client, so never reconfigure or stop somebody else's sync.
static void dc_sync_clock(bool online){
    if(!online || !dc_enabled || dc_clock){
        if(dc.syncing){sntp_stop();dc.syncing=false;}
    }else if(!dc.syncing && !sntp_enabled()){
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        sntp_setoperatingmode(SNTP_OPMODE_POLL);
        sntp_setservername(0,"time.google.com");
        sntp_init();dc.syncing=true;
    }
}
static void dc_poll(bool wifi,unsigned session,unsigned up_pos,unsigned down_pos,bool queued){
    if(!dc_enabled)return;
    uint32_t now=sys_now();
    if(!wifi)session=0;
    if(!wifi || dc_clock)dc_sync_clock(false);
    if(dc.retire)dc_close();
    if(session!=dc.session){
        // A redial must not erase either the normal interval or a failure delay.
        if(dc.gate!=session){
            dc.gate=0;dc.preparing=dc.qualified=false;
        }
        dc_drop_saved();
        if(dc.pcb || dc.lookup || dc.ready || dc.finished){
            dc.last=now;
            if(dc.delay<15000u)dc.delay=15000u;
        }
        dc_close();
        dc.action=HEARTBEAT;
        // A DNS query can arrive in the same PPP batch as IPCP completion.
        if(!session || dc.session){
            memset(dc.candidate,0,sizeof dc.candidate);
            dc.query[0]=0;dc.pending=0;
        }
        dc.game=dc_package(session);
        dc.matched=false;
        if(dc.game){
            dc.query[0]=0;dc.pending=0;
            dbg_event(dc.game->hostname?"DC_GAME_FILTER":"DC_GAME_AMBIGUOUS",IP_ADDR_ANY,0,0,0,0,0);
        }
        dc.session=session;dc.shared=0;
        dc.activity=now;dc.waiting=false;
        dbg_event(session?"DC_START":"DC_STOP",IP_ADDR_ANY,0,0,0,0,dc_clock);
        dc.lookup=dc.ready=dc.finished=false;
        dc_status="DCNOW WAITING";
    }
    if(!session || !dc.hash[0] || dc.gate!=session)return;
    if(dc.preparing){
        if(dc.finished || now-dc.gate_start>=DC_SETUP_MS || (dc.backoff && now-dc.last<dc.delay)){
            dc_release(now,false);
            dc_sync_clock(false);
            return;
        }
        if(dc.connected){dc_release(now,true);return;}
    }else if(!dc.qualified || (dc.action==HEARTBEAT && !dc.pcb && !dc.finished))return;
    if(queued || dc.up_mark!=up_pos || dc.down_mark!=down_pos){
        dc.up_mark=up_pos;dc.down_mark=down_pos;dc.activity=now;
    }
    bool quiet=now-dc.activity>=DC_QUIET_MS;
    if(!dc_clock){
        if(dc.preparing)dc_sync_clock(wifi);
        return;
    }
    if(dc.parked){
        if(now-dc.last<dc.delay || !quiet)return;
        dc.parked=dc.reusable=false;
        dc.code=dc.used=0;dc.sent_query=false;dc.reply[0]=0;
        dc.started=now;
        if(dc.first_send)dc.first_send=false;
        else{
            dc.reused++;
            dbg_event("DC_TLS_REUSE",&dc.ip,443,dc.opened,dc.reused,0,0);
        }
        dc_submit(dc.pcb);
        return;
    }
    // Always service completion and timeout, even under sustained load.
    // A connected but unsent request may be discarded without a failed POST.
    if(dc.connected && !dc.finished && now-dc.started>=15000u){
        dc_close();dc.waiting=true;return;
    }
    if(dc.finished || ((dc.pcb || dc.lookup) && now-dc.started>=15000u)){
        bool complete=dc.finished && dc.pcb && dc.used<sizeof(dc.reply)-1;
        bool ok=complete && dc.code>=200 && dc.code<300;
        if(dc.action==SET_NAME && complete && (dc.code==302 || dc.code==303))ok=true;
        if(ok && dc.action==HEARTBEAT && dc.reusable){
            if(dc.username[0] && !dc.profile_checked)dc_save_tls();
            else dc.parked=true;
        }else dc_close();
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
        if(dc.action==HEARTBEAT)dc_restore_tls();
        dc.last=now;
        if(!ok){
            dc.backoff=dc.backoff?dc.backoff*2:30000u;
            if(dc.backoff>300000u)dc.backoff=300000u;
        }else dc.backoff=0;
        dc.delay=dc.backoff?dc.backoff:15000u;
        return;
    }
    if((dc.pcb && !dc.connected) || dc.lookup)return;
    // Losing keep-alive never starts a fresh handshake in gameplay.
    if(dc.action==HEARTBEAT && !dc.preparing)return;
    if(!dc.preparing && !quiet){
        if(!dc.waiting)dbg_event("DC_DEFER",IP_ADDR_ANY,0,0,0,dc.action,0);
        dc.waiting=true;
        return;
    }
    dc.waiting=false;
    if(dc.connected){
        dc.connected=false;dc.started=now;
        dc_submit(dc.pcb);
        return;
    }
    if(!dc.ready){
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
    altcp_setprio(dc.pcb,TCP_PRIO_MIN);
    altcp_err(dc.pcb,dc_error);
    altcp_recv(dc.pcb,dc_recv);
    if(tls && mbedtls_ssl_set_hostname(altcp_tls_context(dc.pcb),DC_HOST)){
        dc.finished=true;return;
    }
#ifndef DCNOW_HOST_TEST
    if(tls && dc_ticket_valid){
        if(now-dc_ticket_at<300000u && altcp_tls_set_session(dc.pcb,&dc_ticket)==ERR_OK)
            dbg_event("DC_TLS_OFFER",&dc.ip,443,0,0,0,0);
        dc_forget_ticket();
    }
#endif
    if(altcp_connect(dc.pcb,&dc.ip,tls?443:80,dc_connected)!=ERR_OK)dc.finished=true;
}
