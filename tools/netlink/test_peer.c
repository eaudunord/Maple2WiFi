/* Replay the actual Maple transaction handler against an offline echo peer.
 * Run once with M2W_LINK_REPLAY and once without to test production refusal. */
#define M2W_BBA 1
#include "../../firmware/link.h"
#include "netlink_peer.h"
#include <assert.h>
#include <stdio.h>
static uint8_t q[400]={2,0xc0,0xe0,0x80,0,1,0,0,1,0,0,7};
#ifdef M2W_LINK_REPLAY
static unsigned poll(unsigned n,unsigned credit,unsigned seq){
    q[0]=2+(n+3)/4;q[6]=seq>>8;q[7]=seq;q[8]=2;
    q[9]=n;q[10]=((n>>8)<<7)|(credit/4);
    return exchange_frame(q,12+((n+3)&~3u),seq*16667u);
}
static nl_peer peer;
static const char *ctl;
static void echo(unsigned time){
    uint8_t wire[NL_WIRE],buf[NL_UNIT],dst[NL_RX];
    while(used(&up)){
        unsigned size;
        assert(used(&up)>=NL_UNIT);
        take(&up,buf,NL_UNIT);
        assert(nl_send(&peer.tx,buf,NL_UNIT,wire,&size)==NL_UNIT);
        int n=nl_input(&peer,1,42,20002,time,wire,size,dst,sizeof dst,&ctl);
        assert(n==NL_UNIT && !ctl && !memcmp(buf,dst,n));
        put(&down,dst,n);
    }
}
#endif
int main(void){
    assert(!exchange_frame(q,12,0));
#ifndef M2W_LINK_REPLAY
    assert(!desired);
    puts("production refused link OPEN");
#else
    assert(desired && !ethernet_token);online=desired;
    assert(exchange_frame(q,12,1000)==12);
    nl_bind(&peer,1,42,20002,0);
    uint8_t dst[NL_RX];
    const uint8_t ping[]="PING_SHIRO";
    assert(nl_input(&peer,1,43,20002,1,ping,10,dst,sizeof dst,&ctl)==NL_BAD && !ctl);
    assert(nl_input(&peer,1,42,20001,1,ping,10,dst,sizeof dst,&ctl)==NL_BAD && !ctl);
    assert(nl_input(&peer,1,42,20002,1,ping,10,dst,sizeof dst,&ctl)==0 && !strcmp(ctl,"PONG_SHIRO"));
    assert(!poll(385,384,1) && !poll(0,388,1));
    // Lose one Maple response. Retransmit unchanged while another
    // video frame is generated. Send both pending records on the next poll.
    unsigned seq=1,sent=0,got=0;
    for(unsigned frame=1;frame<=601;frame++){
        if(frame%30==2){
            assert(exchange_frame(q,12+NL_UNIT,frame*16667u)==12+(frame==2?0:NL_UNIT));
            assert(!used(&up));
        }else{
            unsigned n=frame==601?0:(frame%30==3?384:192);
            for(unsigned j=0;j<n;j+=192){
                memset(q+12+j,++sent%251,192);
                memcpy(q+12+j,"LQ",2);memcpy(q+46+j,"XX",2);
            }
            unsigned credit=frame%30==3?0:384;
            unsigned bytes=poll(n,credit,seq++);
            unsigned m=reply[9]+((reply[10]&128u)<<1);
            assert(bytes==12+m && m<=credit && !(m%192));
            echo(frame*17);
            if(frame%30==1 && frame!=601)continue;
        }
        unsigned m=reply[9]+((reply[10]&128u)<<1);
        for(unsigned j=0;j<m;j+=192){
            ++got;
            assert(!memcmp(reply+12+j,"LQ",2) && !memcmp(reply+46+j,"XX",2));
            assert(reply[14+j]==got%251);
        }
    }
    assert(got==600 && sent==got && !used(&up) && !used(&down));
    assert(!strcmp(nl_tick(&peer,11000),"PING_SHIRO"));
    assert(!nl_tick(&peer,22000) && !peer.token && !peer.tx.count);
    nl_bind(&peer,2,42,20002,22001);
    assert(nl_input(&peer,1,42,20002,22002,ping,10,dst,sizeof dst,&ctl)==NL_BAD);
    assert(!peer.rx.next && !peer.tx.seq);
    puts("600 updates, 20 lost replies, zero credit, timeout and rematch passed");
#endif
}
