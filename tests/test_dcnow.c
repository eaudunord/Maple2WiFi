// Offline scheduler and request replay. No DNS, HTTP or device access.
#include <dc_profile.h>
#include <sys/time.h>
#define DCNOW_HOST_TEST
static bool network_up=true;
#define ip_addr_isany(...) 0
#define dns_setserver(...)
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
typedef int ip_addr_t,err_t;
struct altcp_pcb {int n;} pcb;
struct altcp_tls_config {int n;} mocktls;
struct pbuf {int tot_len;};
static unsigned now,counts[5],last;
static int mode;
static unsigned sys_now(void){ return now; }
#define sntp_setoperatingmode(...)
#define sntp_setservername(...)
#define sntp_init()
#define sntp_stop()
#define ERR_OK 0
#define ERR_INPROGRESS 1
#define dbg_event(...)
#define dns_gethostbyname(...) 0
#define altcp_tls_create_config_client(...) (&mocktls)
#define altcp_tls_new(...) (&pcb)
#define altcp_tcp_new_ip_type(...) (&pcb)
#define altcp_connect(c,ip,port,cb) cb(NULL,c,0)
#define altcp_err(...)
#define altcp_recv(...)
#define altcp_close(...) 0
#define altcp_abort(...)
#define altcp_output(...)
#define mbedtls_ssl_set_hostname(...) 0
static int submit(char *s,int n);
#define altcp_write(c,s,n,f) submit(s,n)

#include "dcnow.h"

static char form[4096];
static int submit(char *s,int n){
    assert(n==strlen(s));
    counts[dc.action]++;
    char *body=strstr(s,"\r\n\r\n")+4;
    if(dc.action==SET_NAME){
        assert(strstr(body,"&username=Example&email_hash="));
        assert(!strcmp(strstr(body,"&email_hash="),"&email_hash=55502f40dc8b7c769880b10874abc9d0"));
        assert(atoi(strstr(s,"Content-Length: ")+16)==strlen(body));
    }
    if(dc.action==HEARTBEAT){
        if(counts[0]>1)assert(now-last>=15000);
        if(mode==1 || mode==2){
            static const unsigned gap[]={0,0,30000,60000,120000,240000,300000,300000};
            if(counts[0]>1)assert(counts[0]<8 && now-last>=gap[counts[0]]);
        }
        if(mode==6 && counts[0]>1)assert(now-last>=22000);
        last=now;
        if(mode==0)assert(strlen(body)==74 && !strncmp(body,"dns_query=",10));
        else assert(!*body);
    }
    if(dc.action!=HEARTBEAT)assert(counts[0]==1 && mode!=1 && mode!=2);
    if(mode==2 || (mode==6 && dc.action==HEARTBEAT) || (mode==5 && dc.action==SET_NAME))return 0;
    dc.code=mode==1?500:dc.action==SET_NAME?302:200;
    if(dc.action==LOOKUP || dc.action==VERIFY_NAME){
        strcpy(dc.reply,form);
        if(mode==3 || dc.action==VERIFY_NAME){
            char *p=strstr(dc.reply," maxlength=");
            strcpy(p," value=\"Existing\" ></form>");
        }
        dc.used=strlen(dc.reply);
    }
    dc.finished=true;
    return 0;
}
int main(){
    const char *hash="0000000000000000000000000000000000000000000000000000000000000000";
    snprintf(form,sizeof form,"HTTP/1.1 200 OK\r\nSet-Cookie: csrftoken=%s;\r\n\r\n"
        "<form method=\"POST\" action=\"/now/configure/%s/\" id=\"configure-form\">"
        "<input name=\"csrfmiddlewaretoken\" value=\"%s\"><input type=\"text\" name=\"username\""
        " maxlength=\"500\" required id=\"id_username\"><input name=\"email_hash\" id=\"id_email_hash\"></form>",
        hash,hash,hash);
    dc_poll(true,1);assert(!dc.session && !counts[0]);
    uint8_t q[]="\0\1\1\0\0\1\0\0\0\0\0\0\10gameloft\3com\0\0\1\0\1";
    dc_query(q,sizeof q);assert(!dc.query[0]);
    dc_enabled=true;
    for(unsigned i=0;i<sizeof q-1;i++){dc_query(q,i);assert(!dc.query[0]);}
    dc_query(q,sizeof q);assert(dc.pending==1);
    dc.shared=1;dc_query(q,sizeof q);assert(!dc.query[0] && !dc.pending);
    memcpy(q+13,"example1",8);dc_query(q,sizeof q);char expected_hash[65];
    dc_hash("example1.com",expected_hash);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"example2",8);dc_query(q,sizeof q);
    dc_hash("example2.com",expected_hash);assert(!strcmp(dc.query,expected_hash));
    q[sizeof q-4]=28;dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"appspot1",8);q[sizeof q-4]=1;dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"example2",8);
    network_up=false;q[sizeof q-4]=1;q[20]='3';dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    network_up=true;
    dc_enabled=dc_clock=true;
    for(mode=0;mode<7;mode++){
        memset(&dc,0,sizeof dc);memset(counts,0,sizeof counts);
        memset(dc.hash,'0',64);
        strcpy(dc.username,"Example");strcpy(dc.email_hash,"55502f40dc8b7c769880b10874abc9d0");
        if(!mode)dc_query(q,sizeof q);
        for(now=0;now<60000;now++){
            if(mode==6 && dc.pcb && now-dc.started>=7000){dc.code=200;dc.finished=true;}
            dc_poll(true,mode==4?(now%5000==4999?0:1):1);
        }
        unsigned expected[][4]={{4,1,1,1},{2,0,0,0},{2,0,0,0},{4,1,0,0},{4,1,1,1},{2,1,1,0},{3,1,1,1}};
        for(unsigned i=0;i<4;i++)assert(counts[i]==expected[mode][i]);
        printf("%s: GET %u, name POST %u, verify %u, heartbeat %u\n", (const char*[]){"blank","HTTP500","timeout","existing","reconnect each 5s","lost POST response","slow heartbeat"}[mode],counts[1],counts[2],counts[3],counts[0]);
        if(mode==1 || mode==2){
            while(now<900000){dc_poll(true,1);now++;}
            assert(counts[0]==6 && dc.backoff==300000);
        }
    }
}
