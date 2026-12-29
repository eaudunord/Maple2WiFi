/* Offline interoperability experiment. No socket, routing or game hooks.
 * Caller handles OPEN_SHIRO and PING/PONG and validates the peer/session.
 * Per connection state starts zero and is discarded at hangup. */
#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#define NL_DATA "<dataSplit>"
#define NL_PACKET "<packetSplit>"
enum { NL_D=sizeof NL_DATA-1, NL_P=sizeof NL_PACKET-1, NL_UNIT=192, NL_WIRE=1024, NL_RX=1472 };
typedef struct { uint32_t seq; unsigned count, len[4]; uint8_t data[4][NL_UNIT]; } nl_tx;
typedef struct { uint32_t next; } nl_rx;
enum { NL_BAD=-1, NL_GAP=-2, NL_BLOCK=-3 };
static size_t nl_find(const uint8_t *p,size_t n,const char *key,size_t k){
    for(size_t i=0;i+k<=n;i++)if(p[i]=='<'&&!memcmp(p+i,key,k))return i;
    return n;
}
/* Returns input consumed. Keep the same datagram for duplicate sends. */
static unsigned nl_send(nl_tx *s,const uint8_t *src,unsigned n,uint8_t out[NL_WIRE],unsigned *size){
    *size=0;
    if(!n||s->seq==UINT32_MAX)return 0;
    if(n>NL_UNIT)n=NL_UNIT;
    // Split inside either delimiter without changing serial bytes.
    size_t pos=nl_find(src,n,NL_DATA,NL_D);
    if(pos<n)n=pos+1;
    pos=nl_find(src,n,NL_PACKET,NL_P);
    if(pos<n)n=pos+1;
    unsigned i=s->seq%4;
    memcpy(s->data[i],src,n);
    s->len[i]=n;
    if(s->count<4)s->count++;
    _Static_assert(4*(NL_UNIT+NL_D+10)+3*NL_P<=NL_WIRE,"peer receive limit");
    for(unsigned j=0;j<s->count;j++){
        if(j){memcpy(out+*size,NL_PACKET,NL_P);*size+=NL_P;}
        uint32_t num=s->seq-j;
        i=num%4;
        memcpy(out+*size,s->data[i],s->len[i]);*size+=s->len[i];
        memcpy(out+*size,NL_DATA,NL_D);*size+=NL_D;
        char digits[10];unsigned k=0;
        do{digits[k++]='0'+num%10;num/=10;}while(num);
        while(k)out[(*size)++]=digits[--k];
    }
    s->seq++;
    return n;
}
/* Accept the Python sender's five-entry, newest-first history. Never
 * advance on corruption or backpressure. Gaps require explicit resync. */
static int nl_receive(nl_rx *s,const uint8_t *p,unsigned n,uint8_t *dst,unsigned space){
    if(!n||n>NL_RX)return NL_BAD;
    const uint8_t *ptr[5];unsigned len[5],count=0,total=0;
    uint32_t latest=0;
    while(n){
        unsigned chunk=nl_find(p,n,NL_PACKET,NL_P);
        unsigned data=nl_find(p,chunk,NL_DATA,NL_D);
        if(!data||data+NL_D>=chunk||chunk-data-NL_D>10||count==5)return NL_BAD;
        uint32_t seq=0;
        for(unsigned i=data+NL_D;i<chunk;i++){
            unsigned d=p[i]-'0';
            if(d>9||seq>(UINT32_MAX-d)/10)return NL_BAD;
            seq=seq*10+d;
        }
        if(seq==UINT32_MAX)return NL_BAD;
        if(!count)latest=seq;
        if(latest<count||seq!=latest-count)return NL_BAD;
        if(seq<s->next)break;
        ptr[count]=p;len[count++]=data;total+=data;
        if(seq==s->next)break;
        if(chunk==n)return NL_GAP;
        if(n<=chunk+NL_P)return NL_BAD;
        n-=chunk+NL_P;p+=chunk+NL_P;
    }
    if(!count)return 0;
    if(total>space)return NL_BLOCK;
    while(count){--count;memcpy(dst,ptr[count],len[count]);dst+=len[count];}
    s->next=latest+1;
    return total;
}
