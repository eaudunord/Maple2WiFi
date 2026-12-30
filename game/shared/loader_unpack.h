#pragma once
#include "../../firmware/loader_wire.h"
// A single raw LZ4 block. Bound both literal and overlapping match copies.
static int loader_length(const uint8_t **in,const uint8_t *end,unsigned *n){
    if(*n<15)return 1;
    unsigned b;
    do{
        if(*in==end || *n>LD_IMAGE_LIMIT)return 0;
        b=*(*in)++;*n+=b;
    }while(b==255);
    return 1;
}
static int loader_unpack(const uint8_t *p,unsigned len,uint8_t *out,unsigned size){
    const uint8_t *end=p+len;
    unsigned used=0;
    while(p<end){
        unsigned token=*p++,n=token>>4;
        if(!loader_length(&p,end,&n) || n>size-used || n>(unsigned)(end-p))return 0;
        memcpy(out+used,p,n);used+=n;p+=n;
        if(p==end)return used==size;
        if(end-p<2)return 0;
        unsigned distance=p[0]+256u*p[1];p+=2;
        if(!distance || distance>used)return 0;
        n=token&15;
        if(!loader_length(&p,end,&n) || n+4>size-used)return 0;
        for(unsigned i=0;i<n+4;i++,used++)out[used]=out[used-distance];
    }
    return 0;
}
static int loader_mode(uint8_t *image,unsigned size,unsigned off,int retail){
    if(size<12 || off>size-12 || off%4 || memcmp(image+off,LD_MODE_TAG "\0\0\0\0",12))return 0;
    image[off+8]=retail?1:0;
    return 1;
}
