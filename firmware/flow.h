// Core 0 only. Keep complete transport segments until PPP has room for
// worst-case escaping. Do not pin lwIP receive buffers or block the poller.
#pragma once
#define FLOW_DEPTH 8
#define FLOW_RESERVE 4096u
static struct {
    ip_addr_t src;
    uint16_t size;
    uint8_t protocol,tos,data[1480];
} pending_ip[FLOW_DEPTH];
static unsigned flow_first,flow_count;
#ifdef M2W_TIMING
static unsigned udp_arrived,queued_at[FLOW_DEPTH];
#endif
static bool serial_room(unsigned n){
    return used(&down)+2u*(n+40u)+FLOW_RESERVE<=CAP;
}
static err_t send_console(struct pbuf *p,const ip_addr_t *src,uint8_t tos,uint8_t protocol){
    if(!flow_count && serial_room(p->tot_len)){
#ifdef M2W_TIMING
        unsigned before=down.head;
#endif
        err_t rc=ip4_output_if_src(p,src,&console,64,tos,protocol,&serial_net);
#ifdef M2W_TIMING
        if(protocol==IP_PROTO_UDP && rc==ERR_OK)timing_down(udp_arrived,before);
#endif
        return rc;
    }
    if(flow_count==FLOW_DEPTH || p->tot_len>sizeof(pending_ip[0].data)){
        flow.overflow++;
        return ERR_MEM;
    }
    unsigned i=(flow_first+flow_count)%FLOW_DEPTH;
    if(pbuf_copy_partial(p,pending_ip[i].data,p->tot_len,0)!=p->tot_len)return ERR_BUF;
    pending_ip[i].size=p->tot_len;
    pending_ip[i].src=*src;
    pending_ip[i].protocol=protocol;
    pending_ip[i].tos=tos;
#ifdef M2W_TIMING
    queued_at[i]=udp_arrived;
#endif
    flow_count++;
    flow.queued++;
    if(flow_count>flow.peak)flow.peak=flow_count;
    return ERR_OK;
}
static void drain_console(void){
    if(!flow_count || !network_up)return;
    unsigned i=flow_first;
    unsigned n=pending_ip[i].size;
    if(!serial_room(n))return;
    struct pbuf *p=pbuf_alloc(PBUF_IP,n,PBUF_RAM);
    if(!p)return;
    memcpy(p->payload,pending_ip[i].data,n);
#ifdef M2W_TIMING
    unsigned before=down.head;
#endif
    err_t rc=ip4_output_if_src(p,&pending_ip[i].src,&console,64,pending_ip[i].tos,
                               pending_ip[i].protocol,&serial_net);
    pbuf_free(p);
#ifdef M2W_TIMING
    if(pending_ip[i].protocol==IP_PROTO_UDP && rc==ERR_OK)timing_down(queued_at[i],before);
#endif
    if(rc!=ERR_OK){
        flow.failed++;
        dbg_event("PPP_QUEUE_FAIL",&pending_ip[i].src,0,0,0,n,rc);
    }
    flow_first=(i+1)%FLOW_DEPTH;
    flow_count--;
}
