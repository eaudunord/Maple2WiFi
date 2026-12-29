#include "netlink_wire.h"
#include <assert.h>
#include <stdio.h>

int main(void){
    nl_tx tx={0};
    nl_rx rx={0};
    uint8_t src[4*192],out[NL_RX],packet[NL_WIRE];
    unsigned size;
    for(unsigned group=0;group<150;group++){
        for(unsigned j=0;j<4;j++){
            uint8_t *p=src+j*192;
            memset(p,(group*4+j)%251,192);
            memcpy(p,"LQ",2);
            memcpy(p+34,"XX",2);
            assert(nl_send(&tx,p,192,packet,&size)==192 && size<=NL_WIRE);
        }
        // Only the fourth update survived. Retry once space is available.
        assert(nl_receive(&rx,packet,size,out,sizeof src-1)==NL_BLOCK);
        assert(rx.next==group*4);
        assert(nl_receive(&rx,packet,size,out,sizeof out)==sizeof src);
        assert(!memcmp(out,src,sizeof src));
        assert(nl_receive(&rx,packet,size,out,sizeof out)==0);
    }
    nl_rx late={0};
    assert(nl_receive(&late,packet,size,out,sizeof out)==NL_GAP && !late.next);
    const uint8_t bad[]="x<dataSplit>4294967296";
    assert(nl_receive(&late,bad,sizeof bad-1,out,sizeof out)==NL_BAD && !late.next);
    // The Python sender can exceed its own recvfrom(1024) limit.
    uint8_t five[NL_RX];
    unsigned used=0;
    for(int i=4;i>=0;i--){
        memset(five+used,'0'+i,192);
        used+=192;
        int n=snprintf((char *)five+used,sizeof five-used,NL_DATA "%d%s",i,i?NL_PACKET:"");
        assert(n>0 && (unsigned)n<sizeof five-used);
        used+=(unsigned)n;
    }
    assert(used>NL_WIRE);
    assert(nl_receive(&late,five,NL_WIRE,out,sizeof out)==NL_BAD && !late.next);
    assert(nl_receive(&late,five,used,out,sizeof out)==960 && late.next==5);
    for(unsigned i=0;i<960;i++)assert(out[i]=='0'+i/192);
    const uint8_t markers[]="a\0<dataSplit>b<packetSplit>c";
    for(unsigned i=0;i<sizeof markers;){
        unsigned n=nl_send(&tx,markers+i,sizeof markers-i,packet,&size);
        assert(n && nl_receive(&rx,packet,size,out,sizeof out)==(int)n);
        assert(!memcmp(out,markers+i,n));
        i+=n;
    }
    printf("600 updates, gap, retry, duplicate and delimiters passed. State %zu bytes.\n",
           sizeof tx+sizeof rx);
}
