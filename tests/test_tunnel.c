// Isolated lwIP loopback. DNS completion is supplied by the fixture.
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/dns.h"
#include "link.h"
static void *tag;
static int expect_dcnet;
static err_t lookup(const char *host,ip_addr_t *addr,dns_found_callback cb,void *arg){
    assert(!strcmp(host,expect_dcnet?"dcnet.flyca.st":"shumania.ddns.net"));tag=arg;return ERR_INPROGRESS;
}
#define dns_gethostbyname lookup
#define M2W_DCNET_REGIONS
#include "direct.h"
static unsigned ms;
u32_t sys_now(void){return ms;}
u32_t sys_jiffies(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}
static struct tcp_pcb *remote;
static const uint8_t data[]="\0\176\175+++ATH0\r\n\377";
static unsigned received;
static uint8_t captured[8192];
static err_t sink(void *arg,struct tcp_pcb *p,struct pbuf *b,err_t e){
    if(!b){remote=NULL;return tcp_close(p);}
    for(unsigned i=0;i<b->tot_len;i++){
        assert(received<sizeof captured);
        captured[received]=pbuf_get_at(b,i);
        if(!tunnel.tap && received<sizeof data)assert(captured[received]==data[received]);
        received++;
    }
    tcp_recved(p,b->tot_len);pbuf_free(b);return ERR_OK;
}
static err_t accept_peer(void *arg,struct tcp_pcb *p,err_t e){
    remote=p;tcp_recv(p,sink);return ERR_OK;
}
static void poll_for(unsigned n){
    while(n--){ms+=10;sys_check_timeouts();netif_poll_all();direct_poll(desired,ms*1000);}
}
// Model the altcp TLS receive boundary. No application credit is returned
// until a complete 16 KiB TLS 1.2 GCM record (including framing) arrives.
static unsigned held;
static err_t hold_record(void *ctx,struct tcp_pcb *p,struct pbuf *b,err_t e){
    assert(b && e==ERR_OK);
    held+=b->tot_len;
    pbuf_free(b);
    return ERR_OK;
}
static void test_record(void){
    static const uint8_t record[16384+5+8+16];
    tcp_recv(tunnel.pcb,hold_record);
    for(unsigned i=0;i<sizeof record;i+=1024){
        unsigned n=sizeof record-i;
        if(n>1024)n=1024;
        assert(tcp_write(remote,record+i,n,TCP_WRITE_FLAG_COPY)==ERR_OK);
        tcp_output(remote);poll_for(30);
    }
    poll_for(200);
    fprintf(stderr,"Held %u of %zu TLS record bytes before returning credit\n",held,sizeof record);
    assert(held==sizeof record);
    tcp_recved(tunnel.pcb,held);
    tcp_recv(tunnel.pcb,tunnel_receive);
    poll_for(30);
}
static void datagram(const ip_addr_t *src,const uint8_t *buf,unsigned size){
    struct pbuf *b=pbuf_alloc(PBUF_RAW,size,PBUF_RAM);
    assert(b && pbuf_take(b,buf,size)==ERR_OK);
    region_receive(NULL,regions.socket,b,src,7655);
}
static void pong(unsigned index){
    dcnet_region *r=&regions.entries[index];
    uint8_t buf[13]={1,0xc0,0x15,0xdc,2};
    memcpy(buf+5,&regions.sent[regions.round-1],4);memcpy(buf+9,&regions.round,4);
    datagram(&r->ip,buf,sizeof buf);
}
static void discover(void){
    ip_addr_t directory,lease;
    IP4_ADDR(&directory,203,0,113,1);IP4_ADDR(&lease,192,168,1,3);
    const uint8_t reply[]={1,0xc0,0x15,0xdc,3,203,0,113,2,4,'E','a','s','t',
        192,168,1,1,3,'L','A','N',203,0,113,3,4,'W','e','s','t'};
    dcnet_enabled=true;expect_dcnet=1;
    region_reset(true);region_poll(true,0,&lease);
    void *obsolete=tag;
    region_reset(false);region_resolved(NULL,&directory,obsolete);
    assert(!regions.socket && regions.phase==REGION_OFF);
    for(unsigned pass=0;pass<4;pass++){
        region_reset(true);region_poll(true,0,&lease);
        region_resolved(NULL,&directory,obsolete);
        assert(regions.phase==REGION_DNS);
        if(pass==3){
            ms+=2500;region_poll(true,0,&lease);
            assert(regions.phase==REGION_DONE && !regions.best && !regions.socket);break;
        }
        region_resolved(NULL,&directory,tag);
        assert(regions.phase==REGION_LIST);
        datagram(&lease,reply,sizeof reply);
        datagram(&directory,reply,sizeof reply-1);
        assert(regions.phase==REGION_LIST && !regions.count);
        if(pass==2){
            ms+=1000;region_poll(true,0,&lease);
            assert(regions.phase==REGION_DONE && !regions.best && !regions.socket);continue;
        }
        datagram(&directory,reply,sizeof reply);
        assert(regions.phase==REGION_PING && regions.count==2);
        for(unsigned i=0;i<3;i++){
            region_poll(true,0,&lease);
            ms+=25;pong(1);pong(1);
            if(pass)break;
            ms+=60;pong(0);ms+=215;
        }
        if(!pass)ms+=200;
        region_poll(true,pass,&lease);
        assert(regions.phase==REGION_DONE && !regions.socket && regions.best);
        assert(!strcmp(regions.best->name,"WEST") && regions.best->samples==(pass?1:3));
        assert(regions.best->total/regions.best->samples==25);
        region_poll(false,0,&lease);assert(!regions.best && regions.phase==REGION_WAIT);
    }
    region_reset(false);dcnet_enabled=false;expect_dcnet=0;
    puts("DCNet regional selection, duplicates, malformed list, early dial and timeouts passed");
}
int main(void){
    lwip_init();discover();
    ip_addr_t ip;ip_addr_set_loopback(false,&ip);
    struct tcp_pcb *listener=tcp_new();
    assert(tcp_bind(listener,IP_ADDR_ANY,RALLY_PORT)==ERR_OK);
    listener=tcp_listen(listener);assert(listener);tcp_accept(listener,accept_peer);
    assert(!rally_number("DT03520027001") && !rally_number("DT555"));
    const char *dial="atdt03-5200-2700\r";
    desired=1;poll_for(1);
    put(&up,(const uint8_t*)dial,strlen(dial));poll_for(1);
    void *stale=tag;
    desired=2;poll_for(1);
    put(&up,(const uint8_t*)dial,strlen(dial));put(&up,data,sizeof data);poll_for(3);
    tunnel_resolved(NULL,&ip,stale);
    assert(tunnel.state==T_LOOKUP && !used(&down) && used(&up)==sizeof data);
    tunnel_resolved(NULL,&ip,tag);poll_for(50);
    assert(remote && tunnel.state==T_DATA && !peer && received==sizeof data);
    uint8_t buf[64];
    assert(used(&down)==16);take(&down,buf,16);assert(!memcmp(buf,"CONNECT 115200\r\n",16));
    assert(tcp_write(remote,data,sizeof data,TCP_WRITE_FLAG_COPY)==ERR_OK);
    tcp_output(remote);poll_for(40);
    assert(uncredited==sizeof data);take(&down,buf,sizeof data);
    assert(!memcmp(buf,data,sizeof data));poll_for(10);assert(!uncredited);
    test_record();
    desired=0;poll_for(40);assert(!remote && !tunnel.state && !online);
    dcnet_enabled=true;expect_dcnet=1;
    assert(dcnet_port_for("4c690ff4fddb4591","DT555")==7656);
    assert(dcnet_port_for("27db3c778f0de8b8","DT555")==7656);
    assert(dcnet_port_for("113ea59df21a7541","DT555")==7656);
    assert(dcnet_port_for("10ba071256df1581","DT5360010")==7654);
    for(int i=0;i<2;i++){
        listener=tcp_new();
        assert(tcp_bind(listener,IP_ADDR_ANY,i?7656:7654)==ERR_OK);
        listener=tcp_listen(listener);assert(listener);tcp_accept(listener,accept_peer);
        if(i){regions.best=regions.entries;regions.best->ip=ip;}
        received=0;desired=3+i;poll_for(1);
        dial=i?"ATDT5360010\r":"ATDT555\r";
        put(&up,(const uint8_t*)dial,strlen(dial));put(&up,data,sizeof data);poll_for(2);
        if(!i)tunnel_resolved(NULL,&ip,tag);
        poll_for(50);
        assert(remote && tunnel.dcnet && !peer && tunnel.state==T_DATA && received==sizeof data);
        assert(!strcmp(game_route(active),"DCNET"));
        assert(used(&down)==16);take(&down,buf,16);
        assert(!memcmp(buf,"CONNECT 115200\r\n",16));
        assert(tcp_write(remote,"~A~",3,TCP_WRITE_FLAG_COPY)==ERR_OK);
        tcp_output(remote);poll_for(20);
        assert(tcp_write(remote,"B~~C~",5,TCP_WRITE_FLAG_COPY)==ERR_OK);
        tcp_output(remote);poll_for(20);
        unsigned bytes=i?9:8;
        assert(used(&down)==bytes && uncredited==8);
        take(&down,buf,bytes);assert(!memcmp(buf,i?"~A~~B~~C~":"~A~B~~C~",bytes));
        poll_for(20);assert(!uncredited);
        const char *drop="~+++ATZH0\r";
        for(unsigned j=0;drop[j];j++){put(&up,(const uint8_t*)drop+j,1);poll_for(2);}
        poll_for(20);
        assert(modem_idle && !tunnel.state && !remote && received==sizeof data+1 && used(&down)==4);
        take(&down,buf,4);assert(!memcmp(buf,"OK\r\n",4));
        desired=0;poll_for(40);assert(!remote && !tunnel.state && !online);
    }
    listener=tcp_new();assert(tcp_bind(listener,IP_ADDR_ANY,7655)==ERR_OK);
    listener=tcp_listen(listener);assert(listener);tcp_accept(listener,accept_peer);
    received=0;desired=ethernet_token=8;poll_for(1);
    assert(eth_active && !network_up && !peer && !tunnel.state);
    // Two synthetic Ethernet records. Fragment one at both the ring wrap
    // and the TCP prefix. Payload includes AT, PPP and legacy address bytes.
    uint8_t frame[1516]={5,234};
    for(unsigned i=2;i<sizeof frame;i++)frame[i]=i;
    memcpy(frame+14,"\x08\x00\x45\x00~+++ATH0\r\xac\x11\x01\x01",17);
    up.head=up.tail=CAP-1;
    put(&up,frame,1);poll_for(20);
    assert(remote && tunnel.tap && tunnel.state==T_DATA && !network_up);
    assert(!strcmp(game_route(active),"DCNET"));
    assert(received==8 && !memcmp(captured,"\x06\0DCNET\1",8) && used(&up)==1 && !used(&down));
    put(&up,frame+1,1515);put(&up,frame,1516);poll_for(50);
    assert(received==3040 && !used(&up));
    for(unsigned j=8;j<received;j+=1516)
        assert(captured[j]==234 && captured[j+1]==5 && !memcmp(captured+j+2,frame+2,1514));
    assert(tcp_write(remote,captured+8,1,TCP_WRITE_FLAG_COPY)==ERR_OK);
    tcp_output(remote);poll_for(10);assert(!used(&down) && tap_used==1 && uncredited==1);
    assert(tcp_write(remote,captured+9,3031,TCP_WRITE_FLAG_COPY)==ERR_OK);
    tcp_output(remote);poll_for(30);assert(used(&down)==3032 && !tap_used && uncredited==3032);
    uint8_t echo[1516];
    for(int j=0;j<2;j++){take(&down,echo,sizeof echo);assert(!memcmp(frame,echo,sizeof echo));}
    poll_for(10);assert(!uncredited);
    // Synthetic Discover / Offer / Request / ACK with a padded option.
    assert(!tap_trace.count);
    dbg.host=ip;dbg.count=0;
    uint8_t dh[344]={1,86},*ipv4=dh+16,*udp=ipv4+20,*boot=udp+8;
    dh[14]=8;ipv4[0]=0x45;ipv4[2]=1;ipv4[3]=72;ipv4[9]=17;
    udp[4]=1;udp[5]=52;boot[1]=1;boot[2]=6;boot[4]=42;boot[28]=2;
    memcpy(boot+236,"\x63\x82\x53\x63\0\x35\x01",7);
    for(unsigned m=1;m<=4;m+=2){
        unsigned offset=received,k=dbg.count;
        dh[0]=1;dh[1]=86;udp[1]=68;udp[3]=67;boot[0]=1;boot[243]=m;
        put(&up,dh,sizeof dh);poll_for(10);
        assert(received==offset+344 && !memcmp(captured+offset+2,dh+2,342));
        assert(!strcmp(dbg.items[k].kind,"TAP_DHCP_TX") && dbg.items[k].rc==m);
        dh[0]=86;dh[1]=1;udp[1]=67;udp[3]=68;boot[0]=2;boot[243]=m+1;
        assert(tcp_write(remote,dh,sizeof dh,TCP_WRITE_FLAG_COPY)==ERR_OK);
        tcp_output(remote);poll_for(10);
        assert(dbg.count==k+2 && !strcmp(dbg.items[k+1].kind,"TAP_DHCP_RX"));
        assert(dbg.items[k+1].lan==3 && dbg.items[k+1].rc==m+1);
        take(&down,echo,sizeof dh);assert(!memcmp(echo+2,dh+2,342));poll_for(5);
        assert(dbg.count==k+3 && !strcmp(dbg.items[k+2].kind,"TAP_DHCP_DRAIN"));
    }
    boot[4]++;boot[242]=255;tap_observe(dh+2,342,true);
    assert(dbg.items[6].lan==2 && !dbg.items[6].rc);
    for(unsigned i=0;i<100;i++)tap_observe(dh+2,342,true);
    assert(tap_trace.count==32);
    puts("DCNet DHCP trace, matching, malformed option, bounds and ring drain passed");
    desired=0;poll_for(30);assert(!remote && !tunnel.state && !online);
    puts("DCNet TAP prolog, Ethernet byte preservation, split input, wrap, credit and close passed");
    puts("DCNet dial routes, deferred payload, split flags, credits and redial passed");
    puts("Sega Rally dial, stale DNS, binary tunnel, credits and close passed");
}
