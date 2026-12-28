#pragma once
#include <stdint.h>
// fetch returns wire words in host integer order, or NULL on timeout.
// Each request is idempotent. The peer cannot supply a length or destination.
typedef const volatile uint32_t *(*Fetch)(unsigned index,unsigned hash);
static int pull(uint8_t *dest,unsigned capacity,unsigned bytes,unsigned hash,Fetch fetch){
    if(!bytes || bytes>capacity)return 0;
#ifdef CYCLE_PAYLOAD
    // Both overlays are linked on word boundaries and streamed into aligned P2 RAM.
    if(bytes&3)return 0;
#endif
    for(unsigned at=0,index=0;at<bytes;index++){
        const volatile uint32_t *r=0;
        for(unsigned attempt=0;attempt<3;attempt++){
            r=fetch(index,hash);
            if(r && r[0]==0x33e0c081 && r[1]==0x50533031 && r[2]==hash && r[3]==index)break;
            r=0;
        }
        if(!r)return 0;
        unsigned n=bytes-at<192?bytes-at:192;
        for(unsigned j=0;j<n;j+=4){
            unsigned v=r[4+j/4];
#ifdef CYCLE_PAYLOAD
            ((uint32_t*)dest)[(at+j)/4]=__builtin_bswap32(v);
#else
            for(unsigned k=0;k<4 && j+k<n;k++)
                dest[at+j+k]=(uint8_t)(v>>(24-8*k));
#endif
        }
        at+=n;
    }
    return crc(dest,bytes)==hash;
}
#ifndef CYCLE_PAYLOAD
static int stream_install_hash(uint8_t *x,const Plan *p,Fetch fetch,unsigned hash){
    unsigned pad=p->start-p->block;
    if(pad>31 || DRIVER_BYTES>SLOT-pad)return 0;
    // Preserve the stock block until the first valid frame. On any error
    // the caller MUST discard this game image and reload from disc.
    if(!pull(x+p->start,SLOT-pad,DRIVER_BYTES,hash,fetch))return 0;
    for(unsigned i=0;i<pad;i++)x[p->block+i]=0;
    for(unsigned i=pad+DRIVER_BYTES;i<SLOT;i++)x[p->block+i]=0;
    return publish(x,p);
}
#ifndef M2W_CATALOG
static int stream_install(uint8_t *x,const Plan *p,Fetch fetch){
    return stream_install_hash(x,p,fetch,DRIVER_CRC);
}
#endif
#endif
