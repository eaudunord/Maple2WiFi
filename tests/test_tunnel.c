// Isolated lwIP loopback. DNS completion is supplied by the fixture.
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/dns.h"
#include "link.h"
static void *tag;
static err_t lookup(const char *host,ip_addr_t *addr,dns_found_callback cb,void *arg){
    assert(!strcmp(host,"shumania.ddns.net"));tag=arg;return ERR_INPROGRESS;
}
#define dns_gethostbyname lookup
#include "direct.h"
static unsigned ms;
u32_t sys_now(void){return ms;}
u32_t sys_jiffies(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}
static struct tcp_pcb *remote;
static const uint8_t data[]="\0\176\175+++ATH0\r\n\377";
static unsigned received;
static err_t sink(void *arg,struct tcp_pcb *p,struct pbuf *b,err_t e){
    if(!b){remote=NULL;return tcp_close(p);}
    for(unsigned i=0;i<b->tot_len;i++){
        assert(received<sizeof data && pbuf_get_at(b,i)==data[received]);received++;
    }
    tcp_recved(p,b->tot_len);pbuf_free(b);return ERR_OK;
}
static err_t accept_peer(void *arg,struct tcp_pcb *p,err_t e){
    remote=p;tcp_recv(p,sink);return ERR_OK;
}
static void poll_for(unsigned n){
    while(n--){ms+=10;sys_check_timeouts();netif_poll_all();direct_poll(desired,ms*1000);}
}
int main(void){
    lwip_init();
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
    desired=0;poll_for(40);assert(!remote && !tunnel.state && !online);
    puts("Sega Rally dial, stale DNS, binary tunnel, credits and close passed");
}
