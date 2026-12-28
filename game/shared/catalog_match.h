#pragma once
#include "catalog.h"
static int catalog_valid(const uint8_t *c){
    if(memcmp(c,"CAT1",4) || rd(c+4)!=CATALOG_ABI || !rd(c+8) || rd(c+12)>32)return 0;
    for(unsigned i=16;i<28;i+=4)if(!rd(c+i))return 0;
    return 1;
}
static unsigned mapped(const uint8_t *c,const uint8_t *ip,unsigned n,unsigned hash){
    if(!catalog_valid(c))return 0;
    for(unsigned i=0;i<rd(c+12);i++){
        const uint8_t *row=c+128+i*44;
        if(!memcmp(row,ip+32,16) && !memcmp(row+16,ip+64,16) &&
           rd(row+32)==n && rd(row+36)==hash)return rd(row+40);
    }
    return 0;
}
static int scan_library(const uint8_t *x,unsigned n,Plan *p){
    Plan alt;
    int normal=discover(x,n,p),direct=layout(x,n,&alt,0x8c010000u);
    if(normal==direct){
        if(!normal && alt.table && !p->table)*p=alt;
        return 0;
    }
    if(direct)*p=alt;
    return 1;
}
static int cycle_release(const uint8_t *ip,unsigned n,unsigned hash){
    return n==0x176160 && hash==0x83e2ca42 && crc(ip,32768)==0xd5e11389 &&
        !memcmp(ip+64,"MK-51049  V1.007",16);
}
