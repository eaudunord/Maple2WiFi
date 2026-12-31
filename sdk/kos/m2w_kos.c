// One Maple2WiFi device, port D. KOS retains ownership of DMA and VBlank.
#include <kos.h>
#include <stdatomic.h>
#include "maple2wifi.h"
#include "m2w_kos.h"

static m2w_eth eth;
static maple_frame_t frame;
static uint32_t request[255];
static unsigned last_id;
static kthread_t *worker;
static atomic_uint active, resize;
static netif_t dev;

static const volatile uint32_t *bus(void *ctx, uint32_t *data, unsigned n) {
    (void)ctx;
    // KOS automatically unlocks callback-free frames after queue removal.
    // Keep both buffers static even if a delayed DMA outlives our timeout.
    if(n>255 || maple_frame_trylock(&frame)<0) return NULL;
    maple_frame_init(&frame);
    memcpy(request,data,n*4);
    frame.cmd=0x80;
    frame.dst_port=3;
    frame.dst_unit=0;
    frame.length=n;
    frame.send_buf=request;
    if(maple_queue_frame(&frame)<0) {
        if(!frame.queued) frame.state=MAPLE_FRAME_VACANT;
        return NULL;
    }
    uint64_t deadline=timer_ms_gettime64()+250;
    while(frame.state!=MAPLE_FRAME_VACANT) {
        if(timer_ms_gettime64()>=deadline) return NULL;
        thd_sleep(1);
    }
    return (const volatile uint32_t *)frame.recv_buf;
}

static unsigned session(void) {
    if(!last_id) last_id=(unsigned)timer_us_gettime64()&65535u;
    return last_id=last_id%65535u+1;
}

int m2w_kos_probe(unsigned bytes) {
    static const uint8_t test[]="Maple2WiFi";
    uint8_t reply[sizeof test];
    if(irq_inside_int() || worker || dev.flags) return -1;
    int grant=m2w_open(&eth.link,bus,NULL,session(),bytes);
    if(grant<0) return -1;
    int n=m2w_transaction(&eth.link,5,sizeof test,test,reply,sizeof reply);
    int closed=m2w_close(&eth.link);
    return closed==0 && n==(int)sizeof test && !memcmp(test,reply,sizeof test)?grant:-1;
}

static void input(void *ctx,const uint8_t *p,unsigned n) {
    if(atomic_load(&active)) net_input(ctx,p,n);
}

static void *poller(void *arg) {
    (void)arg;
    while(atomic_load(&active)) {
        unsigned change=atomic_exchange(&resize,0);
        if(change) {
            int grant=m2w_set_transfer_size(&eth.link,change-1);
            if(grant<0) break;
            unsigned old=irq_disable();
            if(active) active=(unsigned)grant;
            irq_restore(old);
        }
        if(!atomic_load(&active) || m2w_eth_poll(&eth)<0) break;
    }
    atomic_store(&active,0);
    return NULL;
}

static int tx(netif_t *d,const uint8_t *p,int n,int blocking) {
    (void)d;
    if(n<14 || n>(int)M2W_FRAME_MAX) return NETIF_TX_ERROR;
    // The Pico only forwards IPv4 and ARP.
    if(p[12]!=8 || (p[13]!=0 && p[13]!=6)) return NETIF_TX_ERROR;
    uint64_t deadline=timer_ms_gettime64()+500;
    for(;;) {
        if(!atomic_load(&active)) return NETIF_TX_ERROR;
        // Serialize producers without holding a lock across a Maple poll.
        unsigned old=irq_disable();
        int result=m2w_eth_send(&eth,p,n);
        irq_restore(old);
        if(result==0) return NETIF_TX_OK;
        if(result!=M2W_BUSY) return NETIF_TX_ERROR;
        if(!blocking || irq_inside_int() || thd_get_current()==worker)
            return NETIF_TX_AGAIN;
        if(timer_ms_gettime64()>=deadline) return NETIF_TX_ERROR;
        thd_sleep(1);
    }
}

static int detect(netif_t *d) {
    if(!eth.link.bytes) return -1;
    d->flags|=NETIF_DETECTED;
    return 0;
}
static int init(netif_t *d) { d->flags|=NETIF_INITIALIZED; return 0; }
static int start(netif_t *d) {
    atomic_store(&resize,0);
    atomic_store(&active,eth.link.bytes);
    worker=thd_create(false,poller,NULL);
    if(!worker) { atomic_store(&active,0); return -1; }
    d->flags|=NETIF_RUNNING;
    return 0;
}
static int stop(netif_t *d) {
    atomic_store(&active,0);
    if(worker) thd_join(worker,NULL);
    worker=NULL;
    d->flags&=~NETIF_RUNNING;
    return 0;
}
static int down(netif_t *d) { d->flags&=~NETIF_INITIALIZED; return 0; }
static int noop(netif_t *d) { (void)d; return 0; }
static int multicast(netif_t *d,const uint8_t *list,int n) {
    (void)d; (void)list; (void)n; return 0;
}

unsigned m2w_kos_grant(void) { return atomic_load(&active); }

int m2w_kos_request_size(unsigned bytes) {
    if(!atomic_load(&active) || (bytes && !m2w_size_valid(bytes))) return -1;
    atomic_store(&resize,bytes+1);
    return 0;
}

int m2w_kos_flush(unsigned timeout_ms) {
    if(irq_inside_int() || thd_get_current()==worker) return -1;
    uint64_t end=timer_ms_gettime64()+timeout_ms;
    while(atomic_load(&active)) {
        if(atomic_load(&eth.tail)==atomic_load(&eth.head)) return 0;
        if(timer_ms_gettime64()>=end) break;
        thd_sleep(1);
    }
    return -1;
}

void m2w_kos_shutdown(void) {
    if(!(dev.flags&NETIF_REGISTERED)) return;
    // Stop delivery before KOS tears down the IP stack.
    m2w_kos_flush(500);
    stop(&dev);
    net_shutdown();
    if(net_default_dev==&dev) net_set_default(NULL);
    net_unreg_device(&dev);
    dev.flags=0;
    if(eth.link.bytes) m2w_close(&eth.link);
}

netif_t *m2w_kos_init(unsigned bytes) {
    // Do not probe or select a physical expansion adapter.
    if(irq_inside_int() || dev.flags || net_default_dev || !LIST_EMPTY(net_get_if_list()))
        return NULL;
    if(m2w_eth_open(&eth,bus,NULL,session(),bytes,input,&dev)<0) return NULL;
    dev=(netif_t){
        .name="m2w", .descr="Maple2WiFi on port D",
        .mac_addr={2,0x4d,0x32,0x57,0,2}, .mtu=1500, .mtu6=1500, .hop_limit=64,
        .if_detect=detect, .if_init=init, .if_start=start, .if_stop=stop,
        .if_shutdown=down, .if_tx=tx, .if_tx_commit=noop, .if_rx_poll=noop,
        .if_set_mc=multicast
    };
    if(net_reg_device(&dev)<0) { m2w_close(&eth.link); return NULL; }
    if(net_init(0)<0 || net_default_dev!=&dev || !dev.ip_addr[0] || !atomic_load(&active)) {
        m2w_kos_shutdown();
        return NULL;
    }
    return &dev;
}
