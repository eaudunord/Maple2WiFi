#pragma once
#ifdef M2W_SD_CONFIG
static uint8_t update_key[32];
static ip_addr_t patch_host;
static bool patch_enabled,ota_allowed;
#else
#include "private_update.h"
#define patch_host dbg.host
#define patch_enabled 1
#endif
#include "pico/sha256.h"
#include "dcnet_ce.h"
#include "package_connection.h"
#include "pico/rand.h"
static struct {
    struct udp_pcb *pcb;
    unsigned running,started,sent,index;
    uint8_t query[48],tag[32];
    unsigned package,missing;
} updater;
static int authenticate_kind(int package,const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){
    pico_sha256_state_t s;
    sha256_result_t digest;
    for(unsigned pass=0;pass<2;pass++){
        uint8_t pad[64]={0};
        memcpy(pad,update_key,32);
        for(unsigned i=0;i<64;i++)pad[i]^=pass?0x5c:0x36;
        if(pico_sha256_try_start(&s,SHA256_BIG_ENDIAN,false)!=PICO_OK)return 0;
        pico_sha256_update(&s,pad,64);
        if(pass)pico_sha256_update(&s,digest.bytes,32);
        else{
            if(package)pico_sha256_update(&s,(const uint8_t*)"GET3",4);
            pico_sha256_update(&s,nonce,8);
            if(package)pico_sha256_update(&s,package_id,32);
            pico_sha256_update(&s,data,BUNDLE_SIZE);
        }
        pico_sha256_finish(&s,&digest);
    }
    unsigned diff=0;
    for(unsigned i=0;i<32;i++)diff|=digest.bytes[i]^tag[i];
    if(package)return !diff && !memcmp(data+16,package_id,32);
    const uint8_t *old=cached_bundle?banks[current]:builtin_cat;
    return !diff && !memcmp(data,"CAT1",4) && little(data+4)==CATALOG_ABI &&
        little(data+8)>=little(old+8) && little(data+12)<=32 &&
        (!cached_bundle || little(data+8)>little(old+8) || !memcmp(old,data,BUNDLE_SIZE)) &&
        !memcmp(data+28,"RES1",4) && !memcmp(data+RES_BASE,"RES1",4) &&
        little(data+RES_BASE+4)<=23 && little(data+RES_BASE+8)<=BUNDLE_SIZE;
}
static int authenticate(const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){
    return authenticate_kind(0,data,nonce,tag);
}
#include "resident_cache.h"
#ifdef M2W_SD_CONFIG
#include "package_cache.h"
static int card_present,repository_paired;
#endif
#ifdef M2W_SD
#include "package_sd.h"
#endif
static void got_update(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *addr,u16_t port){
    uint8_t head[16];
    unsigned i=updater.index;
    if(updater.running && i<BUNDLE_PAGES && port==DBG_PORT && ip_addr_cmp(addr,&patch_host) &&
       p->tot_len==(i==BUNDLE_PAGES-1?1072:1040) && pbuf_copy_partial(p,head,16,0)==16 &&
       !memcmp(head,updater.package?"PUT3":"PUT2",4) && !memcmp(head+4,updater.query+4,12) && little(head+12)==i){
        pbuf_copy_partial(p,banks[current^1]+1024*i,1024,16);
        if(i==BUNDLE_PAGES-1)pbuf_copy_partial(p,updater.tag,32,1040);
        updater.index++;updater.sent=sys_now()-250;
    }
    if(updater.running && updater.package && !i && port==DBG_PORT && ip_addr_cmp(addr,&patch_host)
       && p->tot_len==16 && pbuf_copy_partial(p,head,16,0)==16 &&
       !memcmp(head,"NONE",4) && !memcmp(head+4,updater.query+4,12))updater.missing=1;
    pbuf_free(p);
}
static void update_poll(struct netif *sta,int wifi){
    static unsigned trace_start;
    static const char *const stages[]={
        "ARMED","ENTER","REJECT_COMMAND","REJECT_PREFIX_CRC","REJECT_TARGET",
        "REJECT_JUMP","REJECT_LOAD","REJECT_MIDDLE_CRC","REJECT_SUFFIX_CRC",
        "REJECT_WORK_1544","REJECT_WORK_1548","LAUNCH","GAME_CRC","INSTALLED"
    };
    if(!log_card && ip_addr_isany(&dbg.host)){
        exit_out=exit_in;
        tracing=0;scan_pending=0;
    }
    unsigned i=exit_out;
    if(i!=exit_in && !dbg.scan_len && (log_card || (wifi && !ip_addr_isany(&dbg.host)))){
        unsigned stage=exit_records[i%16].stage;
        dbg.scan_len=snprintf(dbg.scan,sizeof dbg.scan,
            "CHUCHU_EXIT id=%u stage=%s value=%08x lost=%u\n",
            i,stages[stage],exit_records[i%16].value,(unsigned)exit_lost);
        exit_out=i+1;
    }
    if(tracing && !scan_pending && sys_now()-trace_start>120000)tracing=0;
    if(scan_pending && !dbg.scan_len && (log_card || (wifi && !ip_addr_isany(&dbg.host)))){
        // UP01 debug record. Send diagnostics through the ordinary debug path.
        if(dbg.count<24){
            uint8_t *p=scan_record;
            dbg.scan_len=snprintf(dbg.scan,sizeof dbg.scan,
                "SCAN product=%.16s crc=%08lx bytes=%lu table=%lx final=%lx block=%lx probe=%lx\n",
                (char*)p+4,(unsigned long)wire32(p),(unsigned long)wire32(p+20),
                (unsigned long)wire32(p+24),(unsigned long)wire32(p+28),
                (unsigned long)wire32(p+32),(unsigned long)wire32(p+36));
            trace_start=sys_now();
            scan_pending=0;
        }
    }
    if(update_state!=REQUESTED && package_state!=PKG_REQUEST)return;
    unsigned now=sys_now();
    int first_poll=!updater.running;
    if(!updater.running){
        updater.running=1;updater.index=0;updater.started=now;updater.sent=now-250;
        uint64_t nonce=get_rand_64();
        updater.package=package_state==PKG_REQUEST;
        updater.missing=0;
        if(updater.package)memcpy(updater.query+16,package_id,32);
        memcpy(updater.query,updater.package?"GET3":"GET2",4);memcpy(updater.query+4,&nonce,8);
    }
    if(updater.package){
#ifdef M2W_FEEDS
        int prefer_github=package_lookup(wifi,first_poll);
        if(prefer_github<0)return;
#else
        int prefer_github=0;
#endif
        if(prefer_github || updater.index==BUNDLE_PAGES || updater.missing || !patch_enabled || !wifi || ip_addr_isany(&patch_host)
           || now-updater.started>3000){
            uint8_t *buf=banks[current^1];
            const char *source="server";
            int valid=updater.index==BUNDLE_PAGES && authenticate_kind(1,buf,updater.query+4,updater.tag);
#ifdef M2W_SD_CONFIG
            if(valid){
                valid=package_shape(buf,little(buf+8));
                if(valid){
                    int saved=package_store(buf,updater.query+4,updater.tag);
                    dbg_event(saved?"PACKAGE_SAVED":"PACKAGE_RAM",IP_ADDR_ANY,0,little(buf+8),0,0,0);
                }
#ifdef M2W_FEEDS
            }else if(prefer_github){
                source=disc_label;valid=1;
#endif
            }
#ifndef M2W_FEEDS
            else if(card_present && sd_package(package_id,buf) && package_shape(buf,little(buf+8))){
                source="sd";
                valid=1;
            }else if(patch_enabled && !updater.missing && repository_paired && updater.index<BUNDLE_PAGES){
                source="flash";
                valid=package_find(buf)>=0;
                if(valid)dbg_event("PACKAGE_CACHE",IP_ADDR_ANY,0,little(buf+8),0,0,0);
            }
#endif
#elif defined(M2W_SD)
            if(!valid){source="sd";valid=sd_package(package_id,buf);}
#endif
            if(valid){
                memset(package_provider,0,sizeof package_provider);
#ifdef M2W_FEEDS
                snprintf(package_provider,sizeof package_provider,"%s",prefer_github?disc_provider:source);
#else
                snprintf(package_provider,sizeof package_provider,"%s",source);
#endif
                unsigned len=little(buf+8);
                pico_sha256_state_t state;
                sha256_result_t digest;
                const uint8_t *hash=NULL;
                if(len>128 && len<=BUNDLE_SIZE &&
                   pico_sha256_try_start(&state,SHA256_BIG_ENDIAN,false)==PICO_OK){
                    pico_sha256_update(&state,buf,len);
                    pico_sha256_finish(&state,&digest);
                    hash=digest.bytes;
                }
                package_medium=package_connection(buf,hash);
                // Adapt only the transfer bank after authenticating and
                // caching the original. Recheck the exact outgoing digest.
                const ce_route *ce=dcnet_enabled?ce_dcnet_package(buf,len,hash):NULL;
                if(ce){
                    len=little(buf+8);
                    valid=pico_sha256_try_start(&state,SHA256_BIG_ENDIAN,false)==PICO_OK;
                    if(valid){
                        pico_sha256_update(&state,buf,len);
                        pico_sha256_finish(&state,&digest);
                        valid=!memcmp(digest.bytes,ce->output,32);
                    }
                    dbg_event("DCNET_STOCK",IP_ADDR_ANY,0,0,0,len,valid);
                }
                if(valid)patch_snapshot(buf,hash,source,active);
            }
            updater.running=0;
            package_state=valid?PKG_READY:PKG_MISS;
            return;
        }
    }else if(updater.index==BUNDLE_PAGES || !patch_enabled || now-updater.started>4700 || ip_addr_isany(&patch_host)){
        int valid=updater.index==BUNDLE_PAGES && authenticate(banks[current^1],updater.query+4,updater.tag);
        if(valid){
            const uint8_t *data=banks[current^1];
            int saved=cache_store(data,updater.query+4,updater.tag);
            dbg_event(saved?"PATCH_SAVED":"PATCH_RAM",IP_ADDR_ANY,0,little(data+8),
                      little(data+RES_BASE+4),little(data+RES_BASE+8),0);
        }
        updater.running=0;
        update_state=valid?VERIFIED:REJECTED;
        return;
    }
    if(!wifi || now-updater.sent<250 ||
       !ip4_addr_net_eq(&patch_host,netif_ip4_addr(sta),netif_ip4_netmask(sta)) ||
       ip4_addr_isbroadcast(&patch_host,sta) || ip_addr_cmp(&patch_host,netif_ip4_addr(sta)))return;
    updater.sent=now;
    if(!updater.pcb){
        updater.pcb=udp_new();
        if(!updater.pcb)return;
        udp_bind_netif(updater.pcb,sta);updater.pcb->ttl=1;
        udp_recv(updater.pcb,got_update,NULL);
    }
    memcpy(updater.query+12,&updater.index,4);
    unsigned len=updater.package?48:16;
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,len,PBUF_RAM);
    if(p){
        pbuf_take(p,updater.query,len);
        udp_sendto_if(updater.pcb,p,&patch_host,DBG_PORT,sta);
        pbuf_free(p);
    }
}
