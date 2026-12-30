#pragma once
#include <stdint.h>
#include <stdatomic.h>
#include <string.h>
#ifdef M2W_DCLOAD
#include "dcload_gate.h"
#endif
#define MAX_DATA 192
#define SERIAL_RX6 224
// Direct mode reports a virtual DTE rate. It does not pace Maple packets.
#define MODEM_BPS 115200
#define MODEM_TEXT_(n) #n
#define MODEM_TEXT(n) MODEM_TEXT_(n)
#define MODEM_RATE MODEM_TEXT(MODEM_BPS)
#define CAP 16384
typedef struct { atomic_uint head, tail; uint8_t data[CAP]; } ring;
static ring up,down;
// Lifetime counters. Each has one writer, including across session resets.
static atomic_uint flow_up_peak,flow_down_peak,flow_busy,flow_zero,flow_retries;
// Core 0 owns both baselines and samples its own ends of the rings.
static unsigned tx_base,rx_base;
static atomic_uint desired,online,last_poll;
static atomic_uint closed_token,expired_token;
static unsigned used(ring *r){return r->head-r->tail;}
// Split only at the physical wrap. Publish the cursor once after both spans.
_Static_assert((CAP&(CAP-1))==0,"power of two ring");
static void put(ring *r,const uint8_t *p,unsigned n){
    if(!n)return;
    unsigned i=r->head;
    unsigned off=i&(CAP-1),part=CAP-off;
    if(part>n)part=n;
    memcpy(r->data+off,p,part);
    if(n>part)memcpy(r->data,p+part,n-part);
    i+=n;
    unsigned level=i-r->tail;
    atomic_uint *peak=r==&up?&flow_up_peak:&flow_down_peak;
    if(level>*peak)*peak=level;
    r->head=i;
}
static void take(ring *r,uint8_t *p,unsigned n){
    if(!n)return;
    unsigned i=r->tail;
    unsigned off=i&(CAP-1),part=CAP-off;
    if(part>n)part=n;
    memcpy(p,r->data+off,part);
    if(n>part)memcpy(p+part,r->data,n-part);
    r->tail=i+n;
}
// Only session transitions on core 0 touch both sides of a ring. Serialize
// them with the bus handler. Core 1 never waits: the console retries a miss.
static atomic_flag transition=ATOMIC_FLAG_INIT;
static void lock_session(void){
    while(atomic_flag_test_and_set(&transition)){}
}
static void unlock_session(void){atomic_flag_clear(&transition);}
static void reset_stream(void){
    lock_session();
    online=0;
    up.tail=up.head;
    down.tail=down.head;
    tx_base=up.tail;
    rx_base=down.head;
    unlock_session();
}
static void disconnect_session(unsigned token){
    lock_session();
    if(desired==token)desired=0;
    if(online==token)online=0;
    unlock_session();
}
static unsigned requested_session(uint32_t now){
    unsigned token=desired;
    // A title can stop polling immediately after its final CLOSE. Finish
    // the queued bytes even if it never comes back for the acknowledgement.
    if(token && closed_token==token && !used(&up)){
        lock_session();
        if(desired==token && !used(&up))desired=0;
        token=desired;
        unlock_session();
    }
    if(token && (int32_t)(now-last_poll)>10000000){
        lock_session();
        if(desired==token && (int32_t)(now-last_poll)>10000000){
            expired_token=token;
            desired=0;
        }
        token=desired;
        unlock_session();
    }
    return token;
}

// Wire bytes follow the Maple header, in most significant byte order.
// Internal tokens distinguish restarts that reuse a 16-bit game session ID.
#ifdef M2W_BBA
#include "bulk.h"
#define FRAME_DATA 512
#define WIRE_CAP BULK_MAX
// Core 0 sets policy before launching the Maple core. Only core 1 changes the grant.
static bulk_config link_bulk;
static unsigned bulk_active;
#else
#define FRAME_DATA MAX_DATA
#define WIRE_CAP FRAME_DATA
#endif
static uint8_t reply[12+WIRE_CAP],previous[12+WIRE_CAP+16];
static unsigned cached,session,expected,generation;
#ifdef M2W_BBA
static atomic_uint ethernet_token;
static atomic_uint dcnet_bba_token;
static unsigned ethernet_version;
#endif
#ifdef M2W_TIMING
// Core 1 publishes compact records only. No formatting or waiting on Maple.
typedef struct {unsigned token,us,first,last,delivered,sample,seq,version,dc[4];} PollEvent;
static PollEvent poll_events[128];
static atomic_uint poll_wr,poll_rd,poll_lost,timing_enabled;
#endif
static unsigned process_frame(const uint8_t *q,unsigned size,unsigned now){
    if(size<12 || q[0]*4u+4!=size || q[1]!=0xc0 || q[2]!=0xe0 || q[3]!=0x80)return 0;
    unsigned id=q[4]*256u+q[5], seq=q[6]*256u+q[7];
    unsigned op=q[8],n=q[9],credit=q[10];
    unsigned extra=0,route_open=0,negotiated=0,requested=0;
    unsigned version=1;
#ifdef M2W_BBA
    if(q[11]==10 || q[11]==11){
        version=q[11];negotiated=1;
        if(version==11){
#ifdef M2W_DCLOAD
            if(op==1 && !dev_enabled(now))return 0;
            route_open=2;
#else
            return 0;
#endif
        }
        if(op==1 || op==4){
            requested=(n<<8)|credit;
            if(requested && !bulk_valid(requested))return 0;
            n=credit=0;
        }
    }
    if(q[11]==3 || q[11]==4 || q[11]==6)version=q[11];
    // Route-aware OPEN only. Negotiate regular v4 for the entire stream.
    if(q[11]==8 && op==1){version=4;route_open=1;}
#ifdef M2W_DCLOAD
    // A dedicated OPEN selects a restricted developer session. DATA uses v4.
    if(q[11]==9 && op==1){
        if(!dev_enabled(now))return 0;
        version=4;route_open=2;
    }
#endif
    // Instrumented UT DATA is v4 plus a fixed, padded-outside-payload trailer.
    // Consume it even when logs are disabled. OPEN, CLOSE and replies stay v4.
    if(q[11]==5 && op==2){version=4;extra=16;}
    if(version==4 || negotiated){
        n=(n<<8)|credit;
        credit=op==2?(negotiated?bulk_active:FRAME_DATA):0;
#ifdef M2W_DCLOAD
        // Only empty developer polls grant RX credit. A response generated
        // inside process_pkt() must not recursively fill its reassembly buffer.
        if(n && desired && desired==dev_token)credit=0;
#endif
    }
#endif
#ifdef M2W_TIMING
    if(q[11]==2 && op==2 && n<=188 && timing_enabled)extra=4;
#endif
    unsigned rx_limit=version==4?FRAME_DATA:version==6?SERIAL_RX6:MAX_DATA;
    unsigned tx_limit=version==4?FRAME_DATA:MAX_DATA;
#ifdef M2W_BBA
    if(negotiated)tx_limit=rx_limit=bulk_active;
#endif
#ifdef M2W_LINK_REPLAY
    // Offline only. No production endpoint until a peer transport owns this
    // session. One length bit plus seven bits of four-byte receive credit.
    _Static_assert(FRAME_DATA>=384,"link replay needs wide buffers");
    if(q[11]==7){
        version=7;
        n|=(credit&128u)<<1;
        credit=(credit&127u)*4u;
        tx_limit=rx_limit=384;
    }
#endif
    unsigned echo=version==10 && op==5;
    if(!id || (!extra && !route_open && q[11]!=version) ||
       n>tx_limit || credit>rx_limit ||
       size!=12+((n+3)&~3u)+extra || op<1 || (op>3+negotiated && !echo) || (op!=2 && !echo && (n || credit)) ||
       (op==1 && seq))return 0;
    unsigned new_mode=0;
#ifdef M2W_BBA
    new_mode=version!=(ethernet_version?ethernet_version:1);
    if(new_mode && op!=1)return 0;
#endif
    if(op==1 && (new_mode || id!=session || !desired || (cached && previous[8]!=1))){
        if(desired && closed_token==desired && used(&up))return 0;
        session=id; expected=cached=0;
        if(!++generation)++generation;
        if(generation==closed_token)closed_token=0;
        if(generation==expired_token)expired_token=0;
        last_poll=now;
#ifdef M2W_BBA
#ifdef M2W_DCLOAD
        dev_token=route_open==2?generation:0;
#endif
        ethernet_version=version;
        ethernet_token=(version==3 || version==4 || negotiated)?generation:0;
#endif
        desired=generation;
    }
    if(id!=session)return 0;
    if(cached && seq==((expected-1)&65535)){
        if((op!=3 && (!desired || online!=desired)) ||
           previous[0]!=q[0] || memcmp(previous,q,size))return 0;
        if(op==3 && desired){
            down.tail=down.head;
            if(used(&up))return 0;
            desired=0;
        }
        flow_retries++;
        last_poll=now;
        return cached;
    }
    if(!desired || closed_token==desired || seq!=expected || (!cached && op!=1))return 0;
    last_poll=now;
    if(online!=desired)return 0;
    if(op==3){
        // Once CLOSE arrives the game grants no more receive credit. Free
        // space so the network side can drain any final outgoing bytes.
        down.tail=down.head;
    }
    // The application test never injects an Ethernet frame. Cache the original
    // response (including timestamp samples) before acknowledging any retry.
    if(echo){
        memcpy(previous,q,size);
        memcpy(reply,q,size);
        reply[1]=0xe0;reply[2]=0xc0;reply[3]=0x81;
        if(!n){
            reply[0]=3;reply[10]=4;
            for(unsigned i=0;i<4;i++)reply[12+i]=now>>(24-i*8);
            size=16;
        }
        expected=(expected+1)&65535;
        return cached=size;
    }
    if(used(&up)+n>CAP){flow_busy++;return 0;}
    memcpy(previous,q,size);
    unsigned available=op==2?used(&down):0;
    unsigned m=available;
    if(m && !credit)flow_zero++;
    if(m>credit)m=credit;
#ifdef M2W_TIMING
    if(op==2 && timing_enabled){
        unsigned w=poll_wr;
        if(w-poll_rd<128){
            unsigned sample=0;
            if(extra==4)for(unsigned j=size-4;j<size;j++)sample=(sample<<8)|q[j];
            PollEvent *p=poll_events+(w&127);
            *p=(PollEvent){generation,now,up.head,up.head+n,down.tail+m,sample,seq,q[11]==5?5:version,{0}};
            // Serial and UT trailers are mutually exclusive. Reuse the event
            // space and snapshot the queue before any concurrent producer adds data.
            if(version==1 || version==6){
                p->dc[0]=m;
                p->dc[1]=available-m;
                p->dc[2]=credit;
                p->dc[3]=rx_limit;
            }
            if(extra==16)for(unsigned i=0;i<4;i++){
                const uint8_t *v=q+size-16+4*i;
                p->dc[i]=((unsigned)v[0]<<24)|(v[1]<<16)|(v[2]<<8)|v[3];
            }
            poll_wr=w+1;
        }else poll_lost++;
    }
#endif
    put(&up,q+12,n);
    unsigned padded=(m+3)&~3u;
    reply[0]=2+padded/4; reply[1]=0xe0; reply[2]=0xc0; reply[3]=0x81;
    memcpy(reply+4,q+4,8); reply[9]=m;
#ifdef M2W_BBA
    if(version==4 || negotiated){
        unsigned field=m;
        if(negotiated && (op==1 || op==4)){
            bulk_active=bulk_grant(version==11?link_bulk:(bulk_config){0},requested);
            field=bulk_active;
        }
        reply[9]=field>>8;reply[10]=field;
    }
#ifdef M2W_LINK_REPLAY
    if(version==7)reply[10]=(m>>8)<<7;
#endif
#endif
#ifdef M2W_TIMING
    if(op==1 && version==1 && timing_enabled)reply[10]=0x54;
#endif
    reply[11]=version;
#ifdef M2W_BBA
    if(route_open==1 && dcnet_bba_token==desired)reply[11]=8;
#endif
    // Only the last word can include padding. Do not clear the payload twice.
    if(m!=padded)memset(reply+12+m,0,padded-m);
    take(&down,reply+12,m);
    expected=(expected+1)&65535;
    cached=12+padded;
    if(op==3){
        closed_token=desired;
        if(used(&up))return 0;
        desired=0;
    }
    return cached;
}

static unsigned exchange_frame(const uint8_t *q,unsigned size,unsigned now){
    if(atomic_flag_test_and_set(&transition))return 0;
    unsigned result=process_frame(q,size,now);
    unlock_session();
    return result;
}
