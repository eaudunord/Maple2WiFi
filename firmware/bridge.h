// Core 0 only. A new TCP stream must begin with a new Maple OPEN once
// a connection has carried a session. Never replay PPP into a new listener.
static struct tcp_pcb *client;
static unsigned active;
static bool connected,bridge_lost;
static uint32_t attempt;
static bool attempted;

static void lost(void *arg,err_t e){
    if(connected){bridge_lost=true;disconnect_session(active);}
    client=NULL;
    connected=false;
}
static err_t receive(void *arg,struct tcp_pcb *p,struct pbuf *b,err_t e){
    if(!b){tcp_abort(p);return ERR_ABRT;} // invokes lost()
    if(b->tot_len>CAP-used(&down))return ERR_MEM;
    for(struct pbuf *q=b;q;q=q->next)put(&down,q->payload,q->len);
    tcp_recved(p,b->tot_len);pbuf_free(b);return ERR_OK;
}
static err_t ready(void *arg,struct tcp_pcb *p,err_t e){
    tcp_nagle_disable(p);connected=true;bridge_lost=false;online=active;return ERR_OK;
}
static void end_stream(bool graceful){
    if(client){
        tcp_err(client,NULL);tcp_recv(client,NULL);
        if(!graceful || !connected || tcp_close(client)!=ERR_OK)tcp_abort(client);
        client=NULL;
    }
    connected=false;
    attempted=false;
}
static void bridge_poll(bool wifi,unsigned id,uint32_t now,const ip_addr_t *ip){
    if(!wifi && connected)disconnect_session(active);
    if(!wifi)id=0;
    if(active!=id){
        reset_stream();
        end_stream(wifi);
        active=id;
    }
    if(!id)return;
    // Bound a half-open connection when the Pi boots late or has restarted.
    if(client && !connected && now-attempt>=8000000u)end_stream(false);
    if(!client && (!attempted || now-attempt>=2000000u)){
        attempted=true;
        attempt=now;
        client=tcp_new();
        if(!client)return;
        tcp_recv(client,receive);tcp_err(client,lost);
        if(tcp_connect(client,ip,20001,ready)!=ERR_OK){tcp_abort(client);return;}
    }
    if(connected && used(&up)){
        unsigned pos=up.tail&(CAP-1),n=used(&up);
        if(n>CAP-pos)n=CAP-pos;
        if(n>tcp_sndbuf(client))n=tcp_sndbuf(client);
        if(n && tcp_write(client,up.data+pos,n,TCP_WRITE_FLAG_COPY)==ERR_OK){
            up.tail+=n;tcp_output(client);
        }
    }
}
