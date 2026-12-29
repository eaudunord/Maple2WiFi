#pragma once
// DCNET_V2 discovery wire format. All work runs on the lwIP polling core.
// Allocate a UDP PCB only while choosing a region. Never delay an AT dial.
#define REGION_PORT 7655
#define REGION_HOST "dcnet.flyca.st"
enum { REGION_OFF, REGION_WAIT, REGION_DNS, REGION_LIST, REGION_PING, REGION_DONE };
typedef struct {
    ip_addr_t ip;
    char name[22];
    uint32_t total;
    uint8_t samples,received;
} dcnet_region;
static struct {
    struct udp_pcb *socket;
    ip_addr_t directory,lease;
    dcnet_region entries[16],*best;
    unsigned phase,count,round,answered;
    uint32_t sent[3];
    uint32_t since;
    uintptr_t cookie;
} regions;
static void region_close(void){
    if(regions.socket)udp_remove(regions.socket);
    regions.socket=NULL;
}
static void region_reset(bool enabled){
    uintptr_t next=regions.cookie+1;
    region_close();
    memset(&regions,0,sizeof regions);
    regions.cookie=next?next:1;
    regions.phase=enabled?REGION_WAIT:REGION_OFF;
}
static void region_finish(void){
    region_close();
    unsigned fastest=UINT32_MAX;
    for(unsigned i=0;i<regions.count;i++){
        dcnet_region *r=&regions.entries[i];
        if(!r->samples)continue;
        unsigned avg=r->total/r->samples;
        if(avg<fastest){fastest=avg;regions.best=r;}
    }
    regions.phase=REGION_DONE;
    dbg_event(regions.best?"DCNET_REGION":"DCNET_DEFAULT",
        regions.best?&regions.best->ip:&regions.directory,REGION_PORT,0,0,
        regions.best?fastest:0,regions.count);
}
static bool region_public(const ip_addr_t *addr){
    unsigned a=ip4_addr1(addr),b=ip4_addr2(addr);
    return a && a<224 && a!=10 && a!=127 && !(a==169 && b==254) &&
        !(a==172 && b>=16 && b<=31) && !(a==192 && b==168) &&
        !(a==100 && b>=64 && b<=127) && !(a==198 && (b==18 || b==19)) &&
        (!netif_default || !ip4_addr_netcmp(addr,netif_ip4_addr(netif_default),netif_ip4_netmask(netif_default)));
}
static bool region_parse(const uint8_t *p,unsigned n){
    unsigned count=0;
    while(n){
        if(n<5 || p[4]>n-5)return false;
        unsigned len=p[4];
        ip_addr_t addr;memcpy(&addr,p,4);
        unsigned j=0;
        while(j<count && !ip_addr_cmp(&addr,&regions.entries[j].ip))j++;
        if(j==count && count<LWIP_ARRAYSIZE(regions.entries) && len && region_public(&addr)){
            dcnet_region *r=&regions.entries[count++];
            r->ip=addr;
            unsigned size=len<21?len:21;
            for(unsigned k=0;k<size;k++){
                char c=p[5+k];
                if(c>='a' && c<='z')c-=32;
                r->name[k]=(c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-'?c:' ';
            }
            r->name[size]=0;
        }
        p+=5+len;n-=5+len;
    }
    regions.count=count;
    return count!=0;
}
static const uint8_t region_magic[]={1,0xc0,0x15,0xdc};
static void region_receive(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *src,u16_t port){
    uint8_t b[512];
    unsigned n=p->tot_len;
    if(pcb==regions.socket && port==REGION_PORT && n>=5 && n<=sizeof b &&
       pbuf_copy_partial(p,b,n,0)==n && !memcmp(b,region_magic,4)){
        if(regions.phase==REGION_LIST && b[4]==3 && ip_addr_cmp(src,&regions.directory) &&
           region_parse(b+5,n-5)){
            regions.phase=REGION_PING;regions.since=sys_now();regions.round=0;
        }else if(regions.phase==REGION_PING && b[4]==2 && n==13 && regions.round){
            // Each echo is independent. A slow region may answer round one
            // after round two has started. Credit each sample only once.
            uint32_t round;memcpy(&round,b+9,4);
            if(round && round<=regions.round && !memcmp(b+5,&regions.sent[round-1],4)){
                unsigned bit=1u<<(round-1);
                for(unsigned i=0;i<regions.count;i++){
                    dcnet_region *r=&regions.entries[i];
                    if(!ip_addr_cmp(src,&r->ip) || (r->received&bit))continue;
                    uint32_t elapsed=sys_now()-regions.sent[round-1];
                    if(elapsed>500)continue;
                    r->total+=elapsed;
                    if(!r->samples++)regions.answered++;
                    r->received|=bit;
                }
            }
        }
    }
    pbuf_free(p);
}
static void region_send(const ip_addr_t *ip,uint32_t stamp,unsigned round){
    uint8_t b[13];memcpy(b,region_magic,4);b[4]=round?1:3;
    memcpy(b+5,&stamp,4);memcpy(b+9,&round,4);
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,round?13:5,PBUF_RAM);
    if(!p)return;
    if(pbuf_take(p,b,p->tot_len)==ERR_OK)udp_sendto(regions.socket,p,ip,REGION_PORT);
    pbuf_free(p);
}
static void region_resolved(const char *name,const ip_addr_t *addr,void *arg){
    if(regions.phase!=REGION_DNS || (uintptr_t)arg!=regions.cookie)return;
    if(!addr || !region_public(addr) || !(regions.socket=udp_new())){region_finish();return;}
    regions.directory=*addr;regions.phase=REGION_LIST;regions.since=sys_now();
    udp_recv(regions.socket,region_receive,NULL);
    region_send(addr,0,0);
}
static void region_poll(bool online_now,unsigned token,const ip_addr_t *lease){
    if(!dcnet_enabled)return;
    if(!online_now || (regions.phase>REGION_WAIT && !ip_addr_cmp(&regions.lease,lease))){
        if(regions.phase!=REGION_WAIT)region_reset(true);
        return;
    }
    if(regions.phase==REGION_DONE || regions.phase==REGION_OFF)return;
    if(token){regions.lease=*lease;region_finish();return;}
    uint32_t now=sys_now(),age=now-regions.since;
    if(regions.phase==REGION_WAIT){
        regions.lease=*lease;regions.phase=REGION_DNS;regions.since=now;
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        ip_addr_t addr;void *tag=(void*)regions.cookie;
        err_t rc=dns_gethostbyname(REGION_HOST,&addr,region_resolved,tag);
        if(rc!=ERR_INPROGRESS)region_resolved(NULL,rc==ERR_OK?&addr:NULL,tag);
    }else if(regions.phase==REGION_DNS){
        if(age>=2500)region_finish();
    }else if(regions.phase==REGION_LIST){
        if(age>=1000)region_finish();
        else if(age>=500 && !regions.round){regions.round=1;region_send(&regions.directory,0,0);}
    }else if(regions.phase==REGION_PING){
        if(age>=1100){region_finish();return;}
        if(regions.round<3 && age>=regions.round*300){
            regions.sent[regions.round++]=now;
            for(unsigned i=0;i<regions.count;i++){
                dcnet_region *r=&regions.entries[i];
                region_send(&r->ip,now,regions.round);
            }
        }
    }
}
