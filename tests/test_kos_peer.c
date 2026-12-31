// Build with make -C sdk fixture.
// Offline Dreamcast fixture. Only custom port-D transfers use this simulated
// adapter. All other KOS Maple requests continue through the real queue.
#include <kos.h>
#include <assert.h>
#define M2W_BBA
#include "link.h"

typedef int err_t;
typedef uint32_t ip4_addr_t;
#define ERR_MEM (-1)
#define ERR_BUF (-2)
#define ERR_OK 0
#define FLOW_RESERVE 4096
#define NETIF_FLAG_UP 1
#define NETIF_FLAG_LINK_UP 2
#define IP4_ADDR(p,a,b,c,d) (*(p)=(a)|((b)<<8)|((c)<<16)|((d)<<24))
#define dbg_event(event,ip,a,b,c,d,result) ((void)(result))
#define drain_console() ((void)0)
struct pbuf { unsigned tot_len; uint8_t payload[1500]; };
struct netif {
    int flags,mtu;
    err_t (*output)(struct netif *,struct pbuf *,const ip4_addr_t *);
};
static struct netif serial_net;
static struct { unsigned overflow,failed; } flow;
static unsigned active,eth_active,network_up,dcnet_enabled;
static ip4_addr_t gateway,console;
static struct pbuf buffer;
#define pbuf_alloc(layer,n,type) (buffer.tot_len=(n),&buffer)
#define pbuf_free(p) ((void)0)
#define pbuf_copy_partial(p,d,n,o) (memcpy((d),(p)->payload+(o),(n)),(n))
static uint16_t inet_chksum(const uint8_t *p,unsigned n) {
    unsigned sum=0;
    for(unsigned i=0;i<n;i+=2) sum+=p[i]+256*p[i+1];
    while(sum>>16) sum=(sum&65535)+(sum>>16);
    return (uint16_t)~sum;
}
static int maple_input(struct pbuf *p,struct netif *net);
#include "virtual_eth.h"

volatile unsigned fixture_packets,fixture_polls;
static int maple_input(struct pbuf *p,struct netif *net) {
    uint8_t *ip=p->payload;
    if(p->tot_len!=1428 || ip[0]!=0x45 || ip[9]!=17 || eth_u16(ip+22)!=4242) return 0;
    // Swap source and destination. Both checksums remain valid.
    for(unsigned i=0;i<6;i++) {
        unsigned a=i<4?12+i:16+i,b=i<4?16+i:18+i;
        uint8_t v=ip[a];ip[a]=ip[b];ip[b]=v;
    }
    fixture_packets++;
    return eth_output(net,p,NULL)==ERR_OK;
}
int __real_maple_queue_frame(maple_frame_t *);
int __wrap_maple_queue_frame(maple_frame_t *f) {
    if(f->cmd!=0x80 || f->dst_port!=3) return __real_maple_queue_frame(f);
    static uint8_t req[1024]={0,0xc0,0xe0,0x80};
    req[0]=f->length;
    for(int i=0;i<f->length;i++) {
        uint32_t w=__builtin_bswap32(f->send_buf[i]);
        memcpy(req+4+i*4,&w,4);
    }
    thd_sleep(16);
    fixture_polls++;
    unsigned n=exchange_frame(req,4+4*f->length,(unsigned)timer_us_gettime64());
    if(desired && online!=desired) {
        reset_stream(); active=online=desired; eth_start();
    }
    if(requested_session((unsigned)timer_us_gettime64())) eth_poll();
    for(unsigned i=0;i<n;i+=4) {
        uint32_t w;
        memcpy(&w,reply+i,4);
        ((volatile uint32_t *)f->recv_buf)[i/4]=__builtin_bswap32(w);
    }
    f->state=MAPLE_FRAME_RESPONDED;
    maple_frame_unlock(f);
    return 0;
}
