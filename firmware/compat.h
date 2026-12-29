#pragma once
// Addresses in the policy table use host order. The wire and lwIP use network order.
#define COMPAT_MAX 24
typedef struct {uint32_t from,to;uint16_t port;uint8_t proto;} redirect_rule;
#define LEGACY(a) {0xcbb32900u+(a),0x92b987b3u,9500,6}
static redirect_rule redirects[COMPAT_MAX]={
    {0xac111202,0x92b987b3,9500,6},{0xac111802,0x92b987b3,9500,6},
    {0xac11010e,0x92b987b3,9500,17},{0xac110101,0x92b987b3,9500,17},
    {0xac100015,0x92b987b3,9500,17},
    LEGACY(98),LEGACY(179),LEGACY(97),LEGACY(126),LEGACY(127),LEGACY(95),LEGACY(170),LEGACY(139),
    {0x3ffbf283,0x92b987b3,8080,6},{0x2d4f20f3,0x0ac80001,8888,6}
};
#undef LEGACY
static unsigned redirect_count=15;
static const char *rule_source="builtin";
static bool standard_ports=true;
static void rule_publish(const redirect_rule *rules,unsigned count){
    standard_ports=true;
    for(unsigned i=0;i<count;i++){
        unsigned p=rules[i].port;
        if(p!=9500 && p!=8888 && p!=8080)standard_ports=false;
    }
    memcpy(redirects,rules,count*sizeof *rules);
    redirect_count=count;
}
static ip_addr_t daytona_wan;
static void observe_port(unsigned port,unsigned proto);
#ifndef M2W_UPDATE
static void observe_port(unsigned port,unsigned proto){}
#endif
static struct {
    unsigned daytona,self,k2,synpsh,corrected,syn,redirect,reverse,blocked,wan,updated;
} fixes;
static bool gamespy_enabled=true;
// Outbound segments only. The caller owns the writable copy and updates
// its checksum before transmission. Never normalize ECN or extended flags.
static bool gamespy_syn(uint8_t *tcp,unsigned len){
    if(len<20 || (tcp[13]&0x17)!=0x02)return false;
    unsigned header=(tcp[12]>>4)*4;
    if(header<20 || header>len)return false;
    fixes.syn++;
    if(tcp[13]!=0x0a || (tcp[12]&15))return false;
    fixes.synpsh++;
    if(!gamespy_enabled)return false;
    tcp[13]=0x02;
    fixes.corrected++;
    return true;
}
typedef struct {
    uint32_t server,original,stamp;
    uint16_t local,port;
    uint8_t proto;
} reply_key;
static reply_key replies[32];
static unsigned reply_ports;
static uint32_t redirect_to(uint32_t addr,unsigned port,unsigned proto){
    // Avoid scanning the table for ordinary game packets.
    if(standard_ports && port!=9500 && port!=8080 && port!=8888)return 0;
    uint32_t host=lwip_ntohl(addr);
    for(unsigned i=0;i<redirect_count;i++){
        const redirect_rule *r=redirects+i;
        if(port==r->port && proto==r->proto && host==r->from)return lwip_htonl(r->to);
    }
    return 0;
}
// Several legacy servers share one replacement. Never synthesize a reply
// to an arbitrary first matching rule. Remember the actual outbound tuple.
static uint32_t compat_tuple(bool out,uint32_t remote,unsigned local,unsigned port,unsigned proto,uint32_t target){
    unsigned mask=1u<<(port&31);
    if(!out && !(reply_ports&mask))return remote;
    uint32_t now=sys_now();
    reply_key *slot=replies;
    for(unsigned i=0;i<32;i++){
        reply_key *r=replies+i;
        if(r->server==(out?target:remote) && r->local==local && r->port==port && r->proto==proto){
            if(!out){
                if(now-r->stamp>=(proto==17?120000u:7440000u))return remote;
                r->stamp=now;fixes.reverse++;
                return r->original;
            }
            slot=r;break;
        }
        if(!r->server || now-r->stamp>now-slot->stamp)slot=r;
    }
    if(!out)return remote;
    reply_ports|=mask;
    *slot=(reply_key){target,remote,now,local,port,proto};
    fixes.redirect++;
    return target;
}
static void compat_in(uint8_t *seg,unsigned len,unsigned ihl,unsigned proto,
                      uint32_t src,uint32_t dst){
    unsigned port=seg[2]*256u+seg[3];
    if(proto==6 && port==5011 && len>=20 && (seg[13]&0x18)==0x18){
        unsigned th=(seg[12]>>4)*4;
        // Match dc2k2's stricter minimum segment length.
        if(th>=20 && len>ihl+th+5 && seg[th]==1){
            memcpy(seg+th+1,&src,4);fixes.k2++;
        }
    }
    if(proto!=17 || port!=12079 || seg[0]*256u+seg[1]!=12079 || ihl!=20 ||
       len<12 || seg[4]*256u+seg[5]!=len)return;
    unsigned l=len-4;
    if((l==27 || l==29 || l==36 || l==38 || l==45 || l==47) &&
       seg[8]==0x20 && seg[11]==0x25 && seg[12]>=2 && seg[12]<=4){
        memcpy(seg+13,&src,4);fixes.daytona++;
        unsigned players=seg[12];
        if(!daytona_wan.addr || (players>2 && l<=35))return;
        for(unsigned i=1;i<players;i++){
            unsigned off=13+i*9;
            if(off+4<=len && !memcmp(seg+off,&daytona_wan.addr,4)){
                memcpy(seg+off,&dst,4);fixes.self++;break;
            }
        }
    }else if(l>48 && l<=53 && !memcmp(seg+8,"\x20\x2b\x42\x21",4)){
        memcpy(seg+45,&src,4);fixes.daytona++;
    }
}
static bool compat_private(uint32_t addr){
    uint32_t a=lwip_ntohl(addr);
    return a>>24==10 || a>>20==0xac1 || a>>16==0xc0a8;
}
