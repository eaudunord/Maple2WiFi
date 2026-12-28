#pragma once
// Core 0 only. Intervals never cross clock domains. Sequence and ring
// positions are unsigned and can wrap. No payloads enter these records.
#ifndef TIMING_US
#define TIMING_US time_us_32()
#endif
enum {LT_POLL,LT_TX,LT_RX,LT_PUMP,LT_UDP_OUT,LT_UDP_IN,LT_COUNT};
// Match only the first response on the same UDP tuple. Report the next
// accepted request as an upper bound on consumption of the previous reply.
enum { Q_FREE,Q_WAIT,Q_QUEUE,Q_STREAM,Q_ACK,Q_DONE };
typedef struct {
    ip_addr_t ip;
    unsigned state,port,dc,tx,rx,size,first,end,chunks,selected,ack,upload,kind,version;
} Lobby;
static struct {
    struct {
        unsigned polls,with_tx,queued,peak,fit,rejects;
        struct {unsigned count,peak;uint64_t sum;} duration[3];
    } dc;
    Lobby lobby[16];
    unsigned delivered,dc_ms;
    unsigned token,seq,stamp,last_ms,skipped,clipped,have_poll;
    struct {unsigned count,peak;uint64_t sum;} metric[LT_COUNT];
    struct {unsigned end,us;} arrival[128];
    unsigned head,tail;
    PollEvent sent[128];
    unsigned begin,end;
    unsigned input_stamp,matched;
} timing;
static void lobby_send(const ip_addr_t *ip,unsigned port,unsigned dc,unsigned kind,unsigned tx){
    Lobby *slot=NULL;
    for(unsigned i=0;i<16;i++){
        Lobby *q=timing.lobby+i;
        if(q->state==Q_WAIT && q->port==port && q->dc==dc && ip_addr_cmp(ip,&q->ip)){
            // A retransmission makes RTT attribution ambiguous.
            q->state=Q_FREE;timing.skipped++;return;
        }
        if(!slot && (!q->state || tx-q->tx>5000000u))slot=q;
    }
    if(!slot){timing.skipped++;return;}
    *slot=(Lobby){.ip=*ip,.port=port,.dc=dc,.tx=tx,.state=Q_WAIT,
        .kind=kind,
        .upload=timing.matched?tx-timing.input_stamp:~0u};
}
static void lobby_receive(const ip_addr_t *ip,unsigned port,unsigned dc,unsigned n,unsigned stamp){
    if(!timing_enabled)return;
    for(unsigned i=0;i<16;i++){
        Lobby *q=timing.lobby+i;
        if(q->state==Q_WAIT && q->dc==dc && q->port==port && ip_addr_cmp(ip,&q->ip)
           && stamp-q->tx<5000000u){
            q->state=Q_QUEUE;q->rx=stamp;q->size=n;return;
        }
    }
}
static void lobby_poll(PollEvent p){
    for(unsigned i=0;i<16;i++){
        Lobby *q=timing.lobby+i;
        if(q->state==Q_ACK){
            q->ack=p.us;q->state=Q_DONE;
        }else if(q->state==Q_STREAM && (int32_t)(p.delivered-q->first)>0 &&
                 p.delivered!=timing.delivered){
            q->chunks++;
            if((int32_t)(p.delivered-q->end)>=0){
                q->selected=p.us;q->state=Q_ACK;q->version=p.version;
            }
        }
    }
    timing.delivered=p.delivered;
}
static int lobby_lines(char *buf,unsigned capacity){
    unsigned len=0;
    for(unsigned i=0;i<16 && capacity-len>=256;i++){
        Lobby *q=timing.lobby+i;
        if(q->state!=Q_DONE)continue;
        char addr[16],upload[12]="na";
        ip4addr_ntoa_r(&q->ip,addr,sizeof addr);
        if(q->upload!=~0u)snprintf(upload,sizeof upload,"%u",q->upload);
        len+=snprintf(buf+len,capacity-len,
            "LOBBY_US peer=%s:%u dc=%u v=%u status=%u bytes=%u wire=%u chunks=%u upload=%s net=%u wait=%u next=%u total=%u\n",
            addr,q->port,q->dc,q->version,q->kind,q->size,q->end-q->first,q->chunks,upload,
            q->rx-q->tx,q->selected-q->rx,q->ack-q->selected,q->ack-q->tx);
        q->state=Q_FREE;
    }
    return len;
}
// Native driver timings use the game's TMU0, never the Pico clock.
static void dc_collect(const PollEvent *p){
    unsigned n=p->last-p->first,depth=p->dc[3]>>24,head=(p->dc[3]>>8)&65535;
    timing.dc.polls++;
    if(n)timing.dc.with_tx++;
    if(depth){
        timing.dc.queued++;
        if(depth>timing.dc.peak)timing.dc.peak=depth;
        if(n && head>=14 && n+2+head<=512)timing.dc.fit++;
    }
    timing.dc.rejects+=p->dc[3]&255;
    for(unsigned i=0;i<3;i++){
        unsigned ticks=p->dc[i];
        if(!ticks)continue;
        unsigned us=((uint64_t)ticks*32+12)/25;
        timing.dc.duration[i].count++;
        timing.dc.duration[i].sum+=us;
        if(us>timing.dc.duration[i].peak)timing.dc.duration[i].peak=us;
    }
}
static int dc_line(char *buf,unsigned capacity,unsigned now){
    if(!timing_enabled || !active || timing.token!=active || !timing.dc.polls ||
       capacity<310 || now-timing.dc_ms<2000)return 0;
    int len=snprintf(buf,capacity,
        "UT_DC_US ms=%u polls=%u tx_polls=%u queued_polls=%u depth_max=%u fit=%u rejects=%u",
        now-timing.dc_ms,timing.dc.polls,timing.dc.with_tx,timing.dc.queued,
        timing.dc.peak,timing.dc.fit,timing.dc.rejects);
    static const char *names[]={"submit","busy","rx"};
    for(unsigned i=0;i<3;i++){
        unsigned n=timing.dc.duration[i].count;
        len+=snprintf(buf+len,capacity-len," %s=%u/%u/%u",names[i],n,
            n?(unsigned)(timing.dc.duration[i].sum/n):0,timing.dc.duration[i].peak);
    }
    buf[len++]='\n';
    timing.dc_ms=now;
    memset(&timing.dc,0,sizeof timing.dc);
    return len;
}
static void timing_add(unsigned i,unsigned us){
    timing.metric[i].count++;
    timing.metric[i].sum+=us;
    if(us>timing.metric[i].peak)timing.metric[i].peak=us;
}
static void timing_collect(void){
    if(!timing_enabled)return;
    if(timing.token!=active){
        memset(&timing,0,sizeof timing);
        timing.token=active;
        timing.dc_ms=timing.last_ms=sys_now();
    }
    unsigned w=poll_wr;
    while(poll_rd!=w){
        PollEvent p=poll_events[poll_rd&127];
        poll_rd++;
        if(p.token!=active)continue;
        if(p.version==5)dc_collect(&p);
        lobby_poll(p);
        if(timing.have_poll && ((timing.seq+1)&65535)==p.seq)
            timing_add(LT_POLL,p.us-timing.stamp);
        timing.have_poll=1;timing.seq=p.seq;timing.stamp=p.us;
        for(unsigned i=0;i<3;i++){
            unsigned v=(p.sample>>(10*i))&1023;
            if(v==1023)timing.clipped++;
            if(v)timing_add(LT_TX+i,((v-1)*4096u+12)/25);
        }
        if(p.last!=p.first){
            if(timing.end-timing.begin==128){timing.begin++;timing.skipped++;}
            timing.sent[timing.end++&127]=p;
        }
        while(timing.tail!=timing.head){
            unsigned i=timing.tail&127;
            if((int32_t)(p.delivered-timing.arrival[i].end)<0)break;
            unsigned us=p.us-timing.arrival[i].us;
            if(us<10000000)timing_add(LT_UDP_IN,us);
            else timing.skipped++;
            timing.tail++;
        }
    }
}
static void timing_down(unsigned start,unsigned before){
    if(!timing_enabled || down.head==before)return;
    for(unsigned j=0;j<16;j++){
        Lobby *q=timing.lobby+j;
        if(q->state==Q_QUEUE && q->rx==start){
            q->first=before;q->end=down.head;q->state=Q_STREAM;break;
        }
    }
    if(timing.head-timing.tail==128){timing.skipped++;return;}
    unsigned i=timing.head++&127;
    timing.arrival[i].us=start;
    timing.arrival[i].end=down.head;
}
static void timing_input(unsigned first,unsigned n){
    timing_collect();
    timing.matched=0;
    while(timing.begin!=timing.end){
        PollEvent *p=&timing.sent[timing.begin&127];
        if((int32_t)(first-p->last)>=0){timing.begin++;continue;}
        // Exclude ambiguous multi-poll batches rather than assigning all
        // datagrams the newest timestamp or changing PPP input batching.
        if((int32_t)(first-p->first)>=0 && (int32_t)(p->last-first)>= (int32_t)n){
            timing.input_stamp=p->us;timing.matched=1;
        }
        break;
    }
}
static int timing_line(char *buf,unsigned capacity,unsigned now){
    if(!timing_enabled || !active || timing.token!=active || capacity<420 ||
       now-timing.last_ms<2000 || !timing.metric[LT_POLL].count)return 0;
    static const char *names[]={"poll","dc_tx","dc_rx","pump","udp_out","udp_in"};
    int len=snprintf(buf,capacity,"LATENCY_US ms=%u missed=%u skipped=%u clipped=%u",
        now-timing.last_ms,(unsigned)poll_lost,timing.skipped,timing.clipped);
    for(unsigned i=0;i<LT_COUNT;i++){
        unsigned n=timing.metric[i].count;
        len+=snprintf(buf+len,capacity-len," %s=%u/%u/%u",names[i],n,
            n?(unsigned)(timing.metric[i].sum/n):0,timing.metric[i].peak);
    }
    buf[len++]='\n';
    memset(timing.metric,0,sizeof timing.metric);
    timing.skipped=timing.clipped=0;
    timing.last_ms=now;
    return len;
}
