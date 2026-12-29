// Offline scheduler and request replay. No DNS, HTTP or device access.
#include <dc_profile.h>
#include <sys/time.h>
#define DCNOW_HOST_TEST
static const char *test_disc;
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
static unsigned starts,stops;
#define sntp_enabled() (starts!=stops)
#define sntp_init() (++starts)
#define sntp_stop() (++stops)
#define ERR_OK 0
#define ERR_INPROGRESS 1
#define dbg_event(...)
#define dns_gethostbyname(...) dns_result
static int dns_result, connect_result;
#define altcp_tls_create_config_client(...) (&mocktls)
#define altcp_tls_new(...) (&pcb)
#define altcp_tcp_new_ip_type(...) (&pcb)
#define altcp_connect(c,ip,port,cb) (connect_result==1?0:connect_result? -1:cb(NULL,c,0))
#define altcp_setprio(...)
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
        assert(strstr(s,"Connection: keep-alive"));
        if(mode==7){
            assert(!*body);
            dc.code=200;dc.reusable=dc.finished=true;
            return 0;
        }
        if(mode==0)assert(strlen(body)==74 && !strncmp(body,"dns_query=",10));
        else assert(!*body);
    }
    if(dc.action!=HEARTBEAT)assert(counts[0]==1 && mode!=1 && mode!=2);
    if(mode==2 || (mode==6 && dc.action==HEARTBEAT) || (mode==5 && dc.action==SET_NAME))return 0;
    if(dc.action==HEARTBEAT && mode!=1)dc.reusable=true;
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
static void reset_test(void){
    memset(&dc,0,sizeof dc);memset(counts,0,sizeof counts);
    memset(dc.hash,'0',64);dc_enabled=true;dc_clock=true;
    now=0;mode=7;dns_result=connect_result=0;
}
static void warm(unsigned id){
    assert(dc_hold(id));
    dc_poll(true,id,1,0,true);
    assert(dc.connected && dc.preparing && !counts[0]);
    dc_poll(true,id,1,0,true);
    assert(!dc_hold(id) && dc.parked && !counts[0]);
}
int main(){
    const char *hash="0000000000000000000000000000000000000000000000000000000000000000";
    snprintf(form,sizeof form,"HTTP/1.1 200 OK\r\nSet-Cookie: csrftoken=%s;\r\n\r\n"
        "<form method=\"POST\" action=\"/now/configure/%s/\" id=\"configure-form\">"
        "<input name=\"csrfmiddlewaretoken\" value=\"%s\"><input type=\"text\" name=\"username\""
        " maxlength=\"500\" required id=\"id_username\"><input name=\"email_hash\" id=\"id_email_hash\"></form>",
        hash,hash,hash);
    dc_poll(true,1,0,0,false);assert(!dc.session && !counts[0]);
    uint8_t q[]="\0\1\1\0\0\1\0\0\0\0\0\0\10gameloft\3com\0\0\1\0\1";
    dc_query(q,sizeof q);assert(!dc.query[0]);
    dc_enabled=true;
    for(unsigned i=0;i<sizeof q-1;i++){dc_query(q,i);assert(!dc.query[0]);}
    dc_query(q,sizeof q);assert(dc.pending==1);
    dc.candidate[0]=0;dc.pending=0;dc.shared=1;dc_query(q,sizeof q);assert(!dc.candidate[0] && !dc.pending);
    memcpy(q+13,"example1",8);dc_query(q,sizeof q);char expected_hash[65];
    dc_digest();dc_hash("example1.com",expected_hash);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"example2",8);dc_query(q,sizeof q);
    dc_digest();dc_hash("example2.com",expected_hash);assert(!strcmp(dc.query,expected_hash));
    q[sizeof q-4]=28;dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"appspot1",8);q[sizeof q-4]=1;dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    memcpy(q+13,"example2",8);
    network_up=false;q[sizeof q-4]=1;q[20]='3';dc_query(q,sizeof q);assert(!strcmp(dc.query,expected_hash));
    network_up=true;
    // No dial / guest Ethernet request, no TLS. A silent setup never
    // sends a heartbeat, even when the user stays offline for a minute.
    reset_test();dc_clock=false;dc_enabled=false;
    dc_sync_clock(true);assert(!starts);
    dc_enabled=true;
    dc_sync_clock(false);assert(!starts);
    sntp_init(); // Redirect updater owns the client.
    dc_sync_clock(true);dc_sync_clock(false);
    assert(starts==1 && !stops && !dc.syncing);
    sntp_stop();
    dc_sync_clock(true);dc_sync_clock(true);
    assert(dc.syncing && starts==2 && !dc.pcb && !counts[0]);
    dc_sync_clock(false);assert(!dc.syncing && stops==2);
    dc_sync_clock(true);dc_clock=true;dc_sync_clock(true);
    assert(starts==3 && stops==3 && !dc.syncing);
    warm(1);assert(starts==3);
    reset_test();dc_clock=false;dc_sync_clock(true);
    assert(dc_hold(1));dc_poll(true,1,0,0,false);
    assert(starts==4 && dc.syncing);
    now=DC_SETUP_MS;dc_poll(true,1,0,0,false);
    dc_traffic(1);now+=60000;dc_poll(true,1,0,0,false);
    assert(starts==4 && stops==4 && !dc.syncing && !counts[0]);
    reset_test();dc_enabled=false;assert(!dc_hold(1));
    dc_enabled=true;dc_poll(true,0,0,0,false);assert(!dc.pcb);
    warm(1);
    for(now=1;now<60000;now+=10)dc_poll(true,1,1,0,false);
    dc_traffic(2);assert(!dc.qualified && !counts[0]);
    dc_traffic(1);dc_poll(true,1,2,0,true);assert(!counts[0]);
    now+=249;dc_poll(true,1,2,0,false);assert(!counts[0]);
    now++;dc_poll(true,1,2,0,false);assert(counts[0]==1);
    dc_poll(true,1,2,0,false);assert(dc.parked);
    dc.retire=true;dc_poll(true,1,2,0,false);
    now+=60000;dc_poll(true,1,2,0,false);
    assert(!dc.pcb && dc.opened==1 && counts[0]==1);
    dc_poll(false,0,0,0,true);assert(!dc.gate && !dc.qualified);
    puts("silent preflight, traffic gating, quiet period and no mid-session reconnect passed");
    for(int fail=0;fail<4;fail++){
        reset_test();now=UINT32_MAX-100;
        if(fail==0)dc_clock=false;
        if(fail==1)dns_result=ERR_INPROGRESS;
        if(fail==2)connect_result=1;
        if(fail==3)connect_result=-1;
        assert(dc_hold(1));
        dc_poll(true,1,1,0,true);
        now+=DC_SETUP_MS-1;dc_poll(true,1,1,0,true);
        assert(dc_hold(1)==(fail!=3));
        now++;dc_poll(true,1,1,0,true);
        assert(!dc_hold(1) && !dc.pcb && !dc.lookup && !dc.syncing);
        dc_traffic(1);dc_clock=true;now+=60000;
        dc_poll(true,1,2,0,false);
        assert(!counts[0] && !dc.pcb);
    }
    reset_test();connect_result=1;assert(dc_hold(1));
    dc_poll(true,1,1,0,true);dc_poll(true,0,0,0,false);
    assert(!dc.pcb && !dc.gate && !dc.preparing);
    connect_result=0;warm(2);
    puts("clock, DNS, TLS, immediate failure, wrap, disconnect and redial passed");
    // Profile lookup, deferred write, timeout and heartbeat reuse.
    for(int m=0;m<7;m++){
        reset_test();mode=m;
        strcpy(dc.username,"Example");strcpy(dc.email_hash,"55502f40dc8b7c769880b10874abc9d0");
        warm(1);dc_traffic(1);
        if(!mode)dc_query(q,sizeof q);
        for(now=0;now<60000;now+=10){
            if(mode==6 && dc.pcb && !dc.parked && dc.action==HEARTBEAT && now-dc.started>=7000)
                dc.code=200,dc.finished=dc.reusable=true;
            bool busy=mode==5 && dc.action==SET_NAME && dc.connected && now<3000;
            dc_poll(true,1,1,0,busy);
            if(mode==5 && now<3000)assert(!counts[SET_NAME]);
        }
        unsigned expected[][4]={{4,1,1,1},{1,0,0,0},{1,0,0,0},{4,1,0,0},{4,1,1,1},{2,1,1,0},{3,1,1,1}};
        for(unsigned i=0;i<4;i++){
            if(counts[i]!=expected[mode][i])fprintf(stderr,"mode %d action %u got %u expected %u\n",mode,i,counts[i],expected[mode][i]);
            assert(counts[i]==expected[mode][i]);
        }
        assert(dc.opened==1);
        if(mode==1 || mode==2){
            assert(dc.backoff==30000);
            dc_poll(true,0,0,0,false);
            assert(dc_hold(2));dc_poll(true,2,0,0,false);
            if(dc.preparing)dc_poll(true,2,0,0,false);
            assert(!dc.preparing);
        }
    }
    puts("profile, heartbeat, HTTP failure, timeouts and backoff passed");
    const char *http[]={
        "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nconnection: Keep-Alive\r\nContent-Length: 2\r\n\r\nok",
        "HTTP/1.1 200 OK\r\ncontent-length: 2\r\n\r\no",
        "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nContent-Length: 2\r\n\r\n",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n",
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nextra",
        "HTTP/1.1 200 OK\r\nContent-Length: 9"};
    const int frames[]={1,1,0,-1,-1,-1,-1,0};
    for(unsigned i=0;i<8;i++)assert(dc_frame(http[i],strlen(http[i]))==frames[i]);
    uint8_t master[]="\0\1\1\0\0\1\0\0\0\0\0\0\6master\7gamespy\3com\0\0\1\0\1";
    assert(sizeof master-1==36);
    memset(&dc,0,sizeof dc);memset(counts,0,sizeof counts);mode=7;
    memset(dc.hash,'0',64);
    test_disc="10ba071256df1581";
    warm(1);dc_traffic(1);
    // Same DNS lookup in the first PPP batch and again after session start.
    dc_query(master,36);
    for(now=0;now<60000;now+=10){
        dc_poll(true,1,0,0,false);
        if(now==10000)dc_query(master,36);
    }
    assert(!dc.query[0] && dc.opened==1 && dc.reused==3 && counts[0]==4 && dc.parked);
    for(;now<85000;now+=10)dc_poll(true,1,now,0,true);
    assert(counts[0]==4);
    dc.retire=true;dc_poll(true,1,now,0,true);assert(!dc.pcb && !dc.parked);
    dc_poll(true,0,0,0,true);
    test_disc="759aee7c30a7bbe9";
    assert(dc_hold(2));dc_poll(true,2,0,0,false);
    dc_query(master,36);dc_query(q,sizeof q);dc_digest();
    dc_hash("master.gamespy.com",expected_hash);
    assert(dc.matched && !strcmp(dc.query,expected_hash));
    dc_poll(true,0,0,0,true);assert(!dc.game && !*dc.query);
    puts("UT/StarLancer DNS selection, HTTP framing and 4 updates on 1 TLS connection passed");
}
