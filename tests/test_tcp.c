// DreamPi TCP client against a real lwIP loopback listener, no LAN required.
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "lwip/init.h"
#include "lwip/timeouts.h"
#include "lwip/tcp.h"
#include "link.h"
#include "bridge.h"

static ip_addr_t loopaddr;
static uint32_t ms;
u32_t sys_now(void){return ms;}
u32_t sys_jiffies(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}
static struct tcp_pcb *server;
static err_t echo(void *arg,struct tcp_pcb *p,struct pbuf *b,err_t e){
    if(!b){server=NULL;return tcp_close(p);}
    assert(e==ERR_OK);
    for(struct pbuf *q=b;q;q=q->next)
        assert(tcp_write(p,q->payload,q->len,TCP_WRITE_FLAG_COPY)==ERR_OK);
    tcp_recved(p,b->tot_len);
    pbuf_free(b);
    return ERR_OK;
}
static err_t accept_peer(void *arg,struct tcp_pcb *p,err_t e){
    assert(e==ERR_OK);
    server=p;
    tcp_recv(p,echo);
    return ERR_OK;
}
static void poll_for(unsigned ticks){
    while(ticks--){
        ms+=10;
        sys_check_timeouts();
        netif_poll_all();
        bridge_poll(true,desired,ms*1000,&loopaddr);
    }
}
int main(void){
    lwip_init();
    ip_addr_set_loopback(false,&loopaddr);
    ms=4294000; // exercise the wrapping microsecond clock
    desired=1;
    poll_for(50);
    assert(!connected && !online);
    struct tcp_pcb *listener=tcp_new();
    assert(listener && tcp_bind(listener,IP_ADDR_ANY,20001)==ERR_OK);
    listener=tcp_listen(listener);
    assert(listener);
    tcp_accept(listener,accept_peer);
    poll_for(120);
    assert(!connected);
    poll_for(80);
    assert(connected && online==1 && server);
    // Exercise both rings across their wrap points.
    up.head=up.tail=down.head=down.tail=CAP-10;
    uint8_t input[192],output[192];
    for(unsigned i=0;i<sizeof(input);i++)input[i]=i;
    put(&up,input,sizeof(input));
    poll_for(80);
    assert(!used(&up) && used(&down)==sizeof(input));
    assert(uncredited==sizeof(input));
    take(&down,output,sizeof(output));
    assert(!memcmp(input,output,sizeof(input)));
    poll_for(5);assert(!uncredited);
    // Stall the consumer for a full window and retain a tail at the sender.
    for(unsigned i=0;i<64;i++){
        assert(tcp_write(server,input,sizeof input,TCP_WRITE_FLAG_COPY)==ERR_OK);
        tcp_output(server);poll_for(2);
    }
    poll_for(80);
    assert(uncredited==used(&down) && uncredited<=TCP_WND && uncredited<64*sizeof input);
    for(unsigned i=0;i<64;i++){
        poll_for(5);
        assert(used(&down)>=sizeof(output));
        take(&down,output,sizeof(output));
        assert(!memcmp(input,output,sizeof input));
    }
    poll_for(5);assert(!used(&down) && !uncredited);
    assert(tcp_close(server)==ERR_OK);server=NULL;
    poll_for(250);
    assert(!client && !online && !desired && !connected && !server);
    desired=2;
    poll_for(50);
    assert(online==2 && connected);
    put(&up,input,16);
    bridge_poll(false,desired,ms*1000,&loopaddr);
    assert(!client && !desired && !online && !used(&up));
    poll_for(300);
    desired=3;
    poll_for(50);
    assert(connected && online==3 && !used(&down));
    desired=0;
    poll_for(50);
    assert(!connected && !server);
    puts("Bridge late listener, echo, FIN, Wi-Fi loss and redial passed");
}
