#pragma once
#include <stdio.h>
#include "lwip/udp.h"
#include "lwip/sys.h"
static const volatile struct {char tag[16];uint8_t host[4];}
    bridge_debug={"MAPLE-DEBUG-01",{0}};
static void bridge_report(struct netif *sta,uint32_t now){
    static uint32_t last;
    static unsigned seq;
    static struct udp_pcb *pcb;
    if(!bridge_debug.host[0] || now-last<2000000u)return;
    last=now;
    ip_addr_t host;
    IP4_ADDR(&host,bridge_debug.host[0],bridge_debug.host[1],bridge_debug.host[2],bridge_debug.host[3]);
    if(!ip4_addr_net_eq(&host,netif_ip4_addr(sta),netif_ip4_netmask(sta)) ||
       ip4_addr_isbroadcast(&host,sta) || ip_addr_cmp(&host,netif_ip4_addr(sta)))return;
    if(!pcb){
        pcb=udp_new();
        if(!pcb)return;
        udp_bind_netif(pcb,sta);pcb->ttl=1;
    }
    static char msg[384];
    int n=snprintf(msg,sizeof msg,
        "M2W1 seq=%u ms=%lu session=%u bridge=%u\n"
        "FLOW up_peak=%u down_peak=%u busy=%u zero_credit=%u retries=%u rx_wait=%u tx_wait=%u pending=%u\n",
        ++seq,(unsigned long)sys_now(),active,(unsigned)connected,
        (unsigned)flow_up_peak,(unsigned)flow_down_peak,(unsigned)flow_busy,
        (unsigned)flow_zero,(unsigned)flow_retries,bridge_rx_busy,bridge_tx_busy,uncredited);
    if(n<=0 || (unsigned)n>=sizeof msg)return;
    struct pbuf *b=pbuf_alloc(PBUF_TRANSPORT,n,PBUF_RAM);
    if(!b)return;
    memcpy(b->payload,msg,n);
    udp_sendto_if(pcb,b,&host,47980,sta);pbuf_free(b);
}
