#pragma once
#include "lwip/tcp.h"
static unsigned uncredited,stream_rx_busy,stream_tx_busy;
_Static_assert(TCP_WND<=CAP,"The TCP receive window must fit the Maple ring");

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
