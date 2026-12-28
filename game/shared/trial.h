#pragma once
#include "install.h"

enum verdict { BAD_DISC, WRONG_REVISION, NO_LAYOUT, LISTED, TRIAL };
static int valid_disc(const uint8_t *ip) {
    if(memcmp(ip,"SEGA SEGAKATANA ",16) || memcmp(ip+37,"GD-ROM",6) ||
       memcmp(ip+96,"1ST_READ.BIN    ",16))return 0;
    for(unsigned i=64;i<80;i++)if(ip[i]<32 || ip[i]>126)return 0;
    return ip[64]!=' ';
}
// Do not let a changed disc header turn a known product into a trial.
static enum verdict inspect(const uint8_t *ip,const uint8_t *x,unsigned n,Plan *p) {
    memset(p,0,sizeof(*p));
    if(!valid_disc(ip) || n<SLOT || n>LIMIT)return BAD_DISC;
    const Release *r=identify(ip);
    if(r){
        if(n!=r->bytes || crc(x,n)!=r->crc)return WRONG_REVISION;
    }else{
        for(unsigned i=0;i<COUNT(allowed);i++)
            if(!memcmp(ip+64,allowed[i].product_version,10))return WRONG_REVISION;
    }
    if(r){
        if(!discover(x,n,p))return NO_LAYOUT;
    }else{
        Plan alt;
        int normal=discover(x,n,p);
        int direct=layout(x,n,&alt,0x8c010000u);
        if(normal==direct){
            if(!normal && alt.table && !p->table)*p=alt;
            return NO_LAYOUT;
        }
        if(direct)*p=alt;
    }
    return r?LISTED:TRIAL;
}
#ifndef M2W_STREAM
// Recheck the staged image after the user prompt. Never trust displayed offsets.
static int launch_trial(const uint8_t *ip,uint8_t *x,unsigned n,int confirmed){
    Plan p;
    if(!confirmed)return 0;
    switch(inspect(ip,x,n,&p)){
        case LISTED:return install(x,n,identify(ip),&p);
        case TRIAL:return apply_plan(x,&p);
        default:return 0;
    }
}
#endif
