// In-memory lwIP, real modem and Ethernet handlers, simulated DCNow socket.
#define LWIP_DONT_PROVIDE_BYTEORDER_FUNCTIONS
#include "lwip/init.h"
#include "lwip/dns.h"
#include "lwip/timeouts.h"
#include <sys/time.h>
#define MAPLE_DCNOW
#define DCNOW_HOST_TEST
static const char *test_disc;
struct altcp_pcb {int n;};
static struct altcp_pcb mock;
static int posts;
#define sntp_setoperatingmode(...)
#define sntp_setservername(...)
#define sntp_init()
#define sntp_enabled() 0
#define sntp_stop()
#define dns_gethostbyname(...) ERR_OK
#define altcp_tls_create_config_client(...) ((struct altcp_tls_config*)&mock)
#define altcp_tls_new(...) (&mock)
#define altcp_tcp_new_ip_type(...) (&mock)
#define altcp_connect(...) ERR_OK
#define altcp_setprio(...)
#define altcp_err(...)
#define altcp_recv(...)
#define altcp_close(...) ERR_OK
#define altcp_abort(...)
#define altcp_output(...)
#define altcp_write(...) (++posts,ERR_OK)
#define mbedtls_ssl_set_hostname(...) 0
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "link.h"
#include "direct.h"
static unsigned ms;
u32_t sys_now(void){return ms;}
unsigned int lwip_port_rand(void){return rand();}

static void spin(unsigned token,unsigned dt){
    ms+=dt;
    direct_poll(token,ms*1000);
    dc_poll(true,token,up.tail,down.head,used(&up)||used(&down));
}
int main(void){
    lwip_init();afo_init();
    dc_enabled=dc_clock=true;memset(dc.hash,'0',64);
    desired=1;spin(1,0);
    put(&up,(const uint8_t*)"ATDT555\r\n",9);
    spin(1,1);spin(1,1000);
    assert(waiting_connect && !dialing && !peer && used(&up)==1 && !used(&down));
    dc_connected(NULL,&mock,ERR_OK);
    spin(1,1);spin(1,1);
    assert(!waiting_connect && dialing && !peer && !used(&up));
    const char result[]="CONNECT " MODEM_RATE "\r\n";
    assert(used(&down)==sizeof(result)-1 && !memcmp(down.data,result,sizeof(result)-1));
    assert(!posts);
    down.tail=down.head;desired=0;spin(0,1);
    assert(!dc.gate && !dialing);

    // Static ARP remains intact until the setup deadline expires.
    desired=ethernet_token=2;spin(2,1);
    assert(!dc.preparing && !dc.gate);
    uint8_t arp[44]={0,42};
    memcpy(arp+8,eth_dc,6);eth_set(arp+14,0x806);eth_set(arp+22,1);
    memcpy(arp+24,eth_dc,6);memcpy(arp+30,&console,4);memcpy(arp+40,&gateway,4);
    put(&up,arp,sizeof arp);
    spin(2,1);spin(2,DC_SETUP_MS-1);
    assert(used(&up)==44 && !used(&down));
    spin(2,1);spin(2,1);
    assert(!used(&up) && used(&down)==44 && !dc.qualified);
    down.tail=down.head;desired=0;spin(0,1);

    // A DHCP discover spanning two transfers is held once, then answered.
    desired=ethernet_token=3;spin(3,1);
    uint8_t frame[288]={0};uint8_t *ip=frame+16,*boot=ip+28;
    eth_set(frame,sizeof frame-2);memcpy(frame+8,eth_dc,6);eth_set(frame+14,0x800);
    ip[0]=0x45;ip[8]=64;ip[9]=17;eth_set(ip+2,272);memset(ip+16,255,4);
    uint16_t cs=inet_chksum(ip,20);memcpy(ip+10,&cs,2);
    eth_set(ip+20,68);eth_set(ip+22,67);eth_set(ip+24,252);
    boot[0]=1;boot[1]=1;boot[2]=6;memcpy(boot+28,eth_dc,6);
    memcpy(boot+236,"\x63\x82\x53\x63\x35\x01\x01\xff",8);
    put(&up,frame,100);spin(3,1);assert(!dc.gate);
    put(&up,frame+100,188);spin(3,1);
    assert(dc.preparing && used(&up)==288 && !used(&down));
    dc_connected(NULL,&mock,ERR_OK);spin(3,1);spin(3,1);
    assert(!used(&up) && used(&down)==344 && eth_reply[286]==2);
    down.tail=down.head;spin(3,30000);
    assert(!dc.qualified && !posts);
    puts("CONNECT ordering, static ARP timeout, split DHCP and silent offline session passed");
}
u32_t sys_jiffies(void){return ms;}
