// Adapt the Pico SDK lwIP PPP codec without modifying the SDK.
// These linker hooks receive only the vj_comp embedded in a PPP PCB.
#pragma once
#include <stddef.h>
#include "netif/ppp/vj.h"

static ppp_pcb *vj_owner(struct vjcompress *v){
    return (ppp_pcb *)((uint8_t *)v - offsetof(ppp_pcb,vj_comp));
}

int __real_sifvjcomp(ppp_pcb *,int,int,int);
int __wrap_sifvjcomp(ppp_pcb *pcb,int tx,int cid,int maxid){
    // IPCP can restart without a new PCB. Discard slot history in both directions.
    struct vjcompress *v=&pcb->vj_comp;
    memset(v,0,sizeof *v);
    vj_compress_init(v);
    // lwIP's compressor walks a circular LRU list, ignoring maxSlotIndex.
    // Link slot zero back to the highest slot the receiver accepted.
    if(tx && maxid>=0 && maxid<MAX_SLOTS)v->tstate[0].cs_next=&v->tstate[maxid];
    return __real_sifvjcomp(pcb,tx || pcb->ipcp_gotoptions.neg_vj,cid,maxid);
}

u8_t __real_vj_compress_tcp(struct vjcompress *,struct pbuf **);
u8_t __wrap_vj_compress_tcp(struct vjcompress *v,struct pbuf **pb){
    ppp_pcb *pcb=vj_owner(v);
    if(!pcb->if4_up || !pcb->ipcp_hisoptions.neg_vj)return TYPE_IP;
    struct pbuf *p=*pb;
    unsigned ihl=(pbuf_get_at(p,0)&15)*4;
    if(ihl<20 || p->len<ihl+20 || pbuf_get_at(p,9)!=IP_PROTO_TCP ||
       pbuf_get_at(p,ihl+12)<0x50)return TYPE_IP;
    return __real_vj_compress_tcp(v,pb);
}

static int vj_invalid(struct vjcompress *v){
    vj_uncompress_err(v);
    return -1;
}

int __real_vj_uncompress_uncomp(struct pbuf *,struct vjcompress *);
int __wrap_vj_uncompress_uncomp(struct pbuf *p,struct vjcompress *v){
    ppp_pcb *pcb=vj_owner(v);
    unsigned ihl=(pbuf_get_at(p,0)&15)*4;
    if(!pcb->if4_up || !pcb->ipcp_gotoptions.neg_vj || p->len<ihl+20 ||
       ihl<20 || (pbuf_get_at(p,0)>>4)!=4 || pbuf_get_at(p,ihl+12)<0x50 ||
       pbuf_get_at(p,9)>pcb->ipcp_gotoptions.maxslotindex)return vj_invalid(v);
    return __real_vj_uncompress_uncomp(p,v);
}

int __real_vj_uncompress_tcp(struct pbuf **,struct vjcompress *);
int __wrap_vj_uncompress_tcp(struct pbuf **pb,struct vjcompress *v){
    // The SDK reads deltas before checking their total length. Check the
    // contiguous prefix and require a seeded receive slot before decoding.
    ppp_pcb *pcb=vj_owner(v);
    const ipcp_options *rx=&pcb->ipcp_gotoptions;
    const uint8_t *b=(*pb)->payload;
    unsigned n=(*pb)->len;
    if(!pcb->if4_up || !rx->neg_vj || n<3)return vj_invalid(v);
    unsigned flags=b[0],slot=v->last_recv,i=1;
    if(flags&NEW_C)slot=b[i++];
    else if(!rx->cflag || (v->flags&VJF_TOSS))return vj_invalid(v);
    if(slot>=MAX_SLOTS || slot>rx->maxslotindex || !v->rstate[slot].cs_hlen)
        return vj_invalid(v);
    i+=2; // TCP checksum
    unsigned special=flags&SPECIALS_MASK;
    if(special==SPECIAL_I || special==SPECIAL_D)flags&=~SPECIALS_MASK;
    for(unsigned bit=NEW_U;bit<=NEW_I;bit<<=1){
        if(bit==TCP_PUSH_BIT || !(flags&bit))continue;
        if(i>=n)return vj_invalid(v);
        i+=b[i]?1:3;
    }
    if(i>n)return vj_invalid(v);
    return __real_vj_uncompress_tcp(pb,v);
}
