// Host replay of the production Maple package endpoint and SH-4 staging logic.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "catalog_bus.h"
static unsigned rd(const uint8_t *p){return little(p);}
static void wr(uint8_t *p,unsigned v){memcpy(p,&v,4);}
#include "package.h"
static uint8_t data[PKG_MAX],image[32768+6291456],low[LOW_SIZE],copy[sizeof image];
static void replay(unsigned n){
    uint8_t q[52]={12,192,224,128,'U','P','0','1'};
    ticket=98;result=1;
    wr(q+8,__builtin_bswap32(256));wr(q+12,__builtin_bswap32(ticket));
    image_digest(image,32768+n,q+16);
    const uint8_t *r=catalog_reply(q,52);
    assert(r && wire32(r+12)==65536 && package_state==PKG_REQUEST);
    assert(!memcmp(package_id,banks[1]+16,32));
    package_state=PKG_READY;
    assert(wire32(catalog_reply(q,52)+12)==65537);
    unsigned len=rd(banks[1]+8);
    assert(len<=PKG_MAX);
    q[0]=3;
    for(unsigned pos=0;pos<len;pos+=192){
        unsigned op=257+pos/192;wr(q+8,__builtin_bswap32(op));
        r=catalog_reply(q,16);
        assert(r && wire32(r+12)==(op<<8|1));
        memcpy(data+pos,r+16,len-pos<192?len-pos:192);
    }
    assert(!memcmp(data,banks[1],len));
    q[15]^=1;assert(!catalog_reply(q,16));
    memcpy(copy,image,n+32768);
    assert(!package_apply(copy,n,data,len-1,low));
    copy[94]^=1;assert(!package_apply(copy,n,data,len,low));copy[94]^=1;
    data[49]^=1;assert(!package_apply(copy,n,data,len,low));data[49]^=1;
    if(data[1]=='W'){
        memcpy(copy,image,n+32768);
        unsigned off=rd(data+128);
        wr(data+128,n);assert(!package_apply(copy,n,data,len,low));wr(data+128,off);
        if(len+9<=PKG_MAX){
            wr(data+len,0);wr(data+len+4,1);wr(data+8,len+9);wr(data+12,rd(data+12)+1);
            assert(!package_apply(copy,n,data,len+9,low));
            wr(data+8,len);wr(data+12,rd(data+12)-1);
        }
    }
    memset(low,255,sizeof low);
    int mode=package_apply(image,n,data,len,low);
    assert(mode);
    if(mode==2){
        assert(rd(image+32768+44)==0x8c004000+rd(data+12));
        assert(!memcmp(low,data+128,len-128));
        for(unsigned i=len-128;i<LOW_SIZE;i++)assert(!low[i]);
    }
    fprintf(stderr,"Verified %.4s, %u bytes, %u pages, mode %d\n",data,len,(len+191)/192,mode);
}
int main(int argc,char **argv){
    assert(argc==4);
    FILE *f=fopen(argv[1],"rb");assert(f);
    unsigned n=fread(image,1,sizeof image,f);fclose(f);assert(n>32768);
    f=fopen(argv[2],"rb");assert(f);
    unsigned len=fread(banks[1],1,PKG_MAX,f);fclose(f);assert(len==rd(banks[1]+8));
    replay(n-32768);
    f=fopen(argv[3],"wb");assert(f);
    assert(fwrite(image+32768,1,n-32768,f)==n-32768);fclose(f);
}
