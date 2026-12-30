#pragma once
#include "lwip/tcp.h"
static unsigned uncredited,stream_rx_busy,stream_tx_busy;
// A full ring refuses the complete callback for lwIP to retry after drain.
// One in-order segment can also release the out-of-order queue. Allow
// for PPP flag insertion (up to one extra byte per pair) or a partial TAP frame.
_Static_assert((TCP_MSS+TCP_OOSEQ_MAX_BYTES)*3/2+1<=CAP,"PPP receive batch too large");
_Static_assert(TCP_MSS+TCP_OOSEQ_MAX_BYTES+1516<=CAP,"TAP receive batch too large");

static err_t stream_receive(struct pbuf *b){
    if(b->tot_len>CAP-used(&down)){stream_rx_busy++;return ERR_MEM;}
    for(struct pbuf *q=b;q;q=q->next)put(&down,q->payload,q->len);
    uncredited+=b->tot_len;
    pbuf_free(b);return ERR_OK;
}
static void stream_credit(struct tcp_pcb *client,unsigned partial){
    // Maple owns the cached reply until the next sequence. Return TCP
    // receive space only after the bytes have left the ring for that cache.
    if(uncredited){
        unsigned pending=used(&down)+partial;
        if(uncredited>pending){
            tcp_recved(client,uncredited-pending);
            uncredited=pending;
        }else if(uncredited>=TCP_WND)stream_rx_busy++;
    }
}
static void stream_pump(struct tcp_pcb *client){
    stream_credit(client,0);
    if(used(&up)){
        unsigned pos=up.tail&(CAP-1),n=used(&up);
        if(n>CAP-pos)n=CAP-pos;
        if(n>tcp_sndbuf(client))n=tcp_sndbuf(client);
        if(n && tcp_write(client,up.data+pos,n,TCP_WRITE_FLAG_COPY)==ERR_OK){
            up.tail+=n;tcp_output(client);
        }else stream_tx_busy++;
    }
}
