// MWP1 and MRL1 operate only on a disposable, contiguous IP + executable image.
#pragma once
#include <stdint.h>
#include <string.h>
#include "digest.h"

#define PKG_MAX 32768u
#define PKG_HEADER 128u
#define LOW_SIZE 16384u
static int package_header(const uint8_t *p,const uint8_t id[32],unsigned n){
    unsigned size=rd(p+8);
    if((memcmp(p,"MWP1",4) && memcmp(p,"MRL1",4)) || rd(p+4)!=n ||
       size<=PKG_HEADER || size>PKG_MAX || memcmp(id,p+16,32) || !p[80] || p[127])return 0;
    for(unsigned i=80;i<127 && p[i];i++)if(p[i]<32 || p[i]>126)return 0;
    return 1;
}
// Invalid output must never be launched. A fail discards the entire staging buffer.
static int package_apply(uint8_t *image,unsigned n,const uint8_t *p,unsigned len,uint8_t *low){
    uint8_t id[32],output[32],*x=image+32768;
    if(n<3988 || n>6291456 || len<PKG_HEADER || len!=rd(p+8))return 0;
    image_digest(image,32768+n,id);
    if(!package_header(p,id,n))return 0;
    unsigned field=rd(p+12);
    if(p[1]=='R'){
        unsigned count=len-PKG_HEADER;
        if(!low || count>LOW_SIZE || (field&1) || field>=count)return 0;
        image_digest(p+PKG_HEADER,count,output);
        if(memcmp(output,p+48,32))return 0;
        memset(low,0,LOW_SIZE);
        memcpy(low,p+PKG_HEADER,count);
        wr(x+44,0x8c004000u+field);
        return 2;
    }
    unsigned pos=PKG_HEADER,last=0;
    if(!field)return 0;
    for(unsigned i=0;i<field;i++){
        if(len-pos<8)return 0;
        unsigned off=rd(p+pos),count=rd(p+pos+4);
        pos+=8;
        if(!count || off<last || off>=n || count>n-off || count>len-pos)return 0;
        memcpy(x+off,p+pos,count);
        pos+=count;last=off+count;
    }
    if(pos!=len)return 0;
    image_digest(x,n,output);
    return !memcmp(output,p+48,32);
}
