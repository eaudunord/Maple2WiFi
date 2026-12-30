// A one-shot, flat homebrew binary with dc-tool-ip 2.x -n -x.
// Only call accept_command after both network checksums have passed.
#pragma once
#include <stdint.h>
#include <string.h>
#define PROGRAM_BASE 0x0c010000u
#define PROGRAM_MAX 0x100000u
typedef struct {
    uint32_t peer,local,bytes,port;
    int complete;
} transfer;
static unsigned be16(const uint8_t *p){return p[0]*256u+p[1];}
static unsigned be32(const uint8_t *p){return be16(p)*65536u+be16(p+2);}
static int for_client(const transfer *t,const uint8_t *p,unsigned n){
    return n>=54 && n<=1494 && be16(p+12)==0x0800 && p[14]==0x45 &&
        be16(p+16)==n-14 && !(be16(p+20)&0xbfff) && p[23]==17 &&
        be32(p+26)==t->peer && be32(p+30)==t->local &&
        be16(p+34) && be16(p+36)==53535 && be16(p+38)==n-34;
}
static int accept_command(transfer *t,const uint8_t *cmd,unsigned n,unsigned port){
    if(n<12)return 0;
    unsigned addr=be32(cmd+4),size=be32(cmd+8);
    if(!memcmp(cmd,"VERS",4) && n==12 && (addr>>16)==2 && !size){
        t->port=port;t->bytes=0;t->complete=0;
        return 1;
    }
    if(!t->port || t->port!=port)return 0;
    if(!memcmp(cmd,"LBIN",4)){
        if(n!=12 || addr!=PROGRAM_BASE || !size || size>PROGRAM_MAX)return 0;
        t->bytes=size;t->complete=0;
        return 1;
    }
    if(!t->bytes)return 0;
    if(!memcmp(cmd,"PBIN",4)){
        unsigned off=addr-PROGRAM_BASE;
        if(off>=t->bytes || off%1440 || t->complete)return 0;
        unsigned left=t->bytes-off;
        return size==(left<1440?left:1440) && n==size+12;
    }
    if(!memcmp(cmd,"DBIN",4))return n==12 && !addr && !size;
    return !memcmp(cmd,"EXEC",4) && n==12 && addr==PROGRAM_BASE && !size && t->complete;
}
