#pragma once
#include "feed_store.h"
#ifndef FEED_TEST
#include "lwip/altcp_tcp.h"
#endif
static int github_first(void){return feeds.first && feed_match();}
static int release_path(char *out,size_t cap,const char *tag){
    if(!*tag)return 0;
    int n=snprintf(out,cap,"/eaudunord/Maple2WiFi/refs/tags/%s/",tag);
    return n>0 && (size_t)n<cap;
}
#ifndef FEED_TEST
#include "loader_store.h"
static unsigned ld_stamp;
static int ld_ready,ld_restart;
#endif
enum { FEED_CHECK=1,FEED_PATCH,FEED_FW,LD_CHECK,LD_INSTALL,LD_CHANNEL,DISC_PATCH,DISC_INDEX };
static struct {
    struct altcp_tls_config *tls;
    struct altcp_pcb *pcb;
    struct pbuf *queue;
    ip_addr_t ip;
    unsigned job,start,used,headers,stamp,token;
    bool pending,ready,failed,eof,clock,automatic;
    source_url endpoint;
    unsigned source;
    char root[96],path[96],index[513],head[2049];
} gh;
static int feed_offer;
static unsigned selected_source;
#ifndef FEED_TEST
static int auto_next=-1;
static char firmware_tag[49],loader_tag[49],disc_tag[49];
static int disc_index,disc_status;
static unsigned disc_deadline;
static uint8_t patch_sig[64];
static feed_entry manual_entry,fw_choices[SOURCE_COUNT];
static loader_manifest ld_choices[SOURCE_COUNT];
static const char *disc_label;
#endif
static const char *feed_status="Ready to check";
#ifndef FEED_TEST
static void feed_end(const char *status){
    if(gh.automatic && (gh.job==FEED_CHECK || gh.job==FEED_FW))
        auto_next=next_source(gh.source+1,1);
    if(gh.job>=DISC_PATCH && !disc_status)disc_status=-1;
    if(gh.clock)sntp_stop();
    if(gh.pcb){
        altcp_err(gh.pcb,NULL);altcp_recv(gh.pcb,NULL);
        altcp_abort(gh.pcb);
    }
    if(gh.queue)pbuf_free(gh.queue);
    if(gh.tls)altcp_tls_free_config(gh.tls);
    unsigned token=gh.token,stamp=gh.stamp;
    if(gh.job==LD_CHECK || gh.job==LD_INSTALL)ld_stamp=sys_now();
    else if(gh.job<DISC_PATCH)stamp=sys_now();
    memset(&gh,0,sizeof gh);gh.token=token;gh.stamp=stamp;
    feed_status=status;
}
static void feed_begin(unsigned job,bool automatic){
    gh.job=job;gh.automatic=automatic;gh.start=sys_now();
    gh.source=selected_source;
    if(selected_source>=sources.count || !parse_url(sources.items[selected_source].url,&gh.endpoint)){
        feed_end("Invalid source");return;
    }
    if(sources.items[selected_source].official){
        const char *tag=job==FEED_FW?firmware_tag:job==DISC_PATCH?disc_tag:
            (job==LD_CHECK || job==LD_INSTALL)?loader_tag:NULL;
        if(tag){
            if(!release_path(gh.root,sizeof gh.root,tag)){feed_end("Check channel first");return;}
            gh.endpoint.path=gh.root;
        }
    }
    if(job==DISC_PATCH){
        const uint8_t *id=package_id;
        char hex[65];
        for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",id[i]);
        snprintf(gh.path,sizeof gh.path,"patches/%s.bin",hex);
    }else if(job==LD_CHECK || job==LD_INSTALL){
        feed_offer=0;ld_ready=0;
        if(job==LD_CHECK){
            strcpy(gh.path,"loader/loader.idx");feed_status="Checking loader";
        }else{
            char hex[65];
            for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",ld_offer.packed_sha[i]);
            snprintf(gh.path,sizeof gh.path,"loader/%s.lz4",hex);
            feed_status="Downloading loader";
        }
    }else if(job==FEED_CHECK || job==LD_CHANNEL || job==DISC_INDEX){
        feed_offer=0;
        strcpy(gh.path,"device.txt");
        feed_status=job==LD_CHANNEL?"Checking loader channel":"Checking firmware";
    }else{
        int fw=job==FEED_FW;
        const uint8_t *hash=fw?feeds.seen.hash:feeds.seen.digest;
        char hex[65];
        for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",hash[i]);
        snprintf(gh.path,sizeof gh.path,"%s/%s.%s",fw?"firmware":"packages",hex,fw?"bin":"m2w");
        feed_status=fw?"Downloading firmware":"Downloading patch";
    }
}
static void feed_dns(const char *host,const ip_addr_t *ip,void *arg){
    if(!gh.pending || (uintptr_t)arg!=gh.token)return;
    gh.pending=false;
    if(!ip){gh.failed=true;return;}
    gh.ip=*ip;gh.ready=true;
}
static void feed_err(void *arg,err_t err){
    gh.pcb=NULL;
    if(!gh.eof)gh.failed=true;
}
static err_t feed_rx(void *arg,struct altcp_pcb *c,struct pbuf *p,err_t err){
    if(err!=ERR_OK)gh.failed=true;
    if(!p){gh.eof=true;return ERR_OK;}
    if(gh.queue && gh.queue->tot_len+p->tot_len>32768){
        gh.failed=true;pbuf_free(p);
    }else if(gh.queue)pbuf_cat(gh.queue,p);
    else gh.queue=p;
    return ERR_OK;
}
static err_t feed_connect(void *arg,struct altcp_pcb *c,err_t err){
    char query[512];
    int n=snprintf(query,sizeof query,"GET %s%s HTTP/1.0\r\nHost: %s:%u"
        "\r\nAccept-Encoding: identity\r\nConnection: close\r\nUser-Agent: Maple2WiFi\r\n\r\n",
        gh.endpoint.path,gh.path,gh.endpoint.host,gh.endpoint.port);
    if(err || n<1 || n>=sizeof query || (gh.endpoint.tls && mbedtls_ssl_get_verify_result(altcp_tls_context(c))) ||
       altcp_write(c,query,n,TCP_WRITE_FLAG_COPY)!=ERR_OK)gh.failed=true;
    else altcp_output(c);
    return ERR_OK;
}
#endif
static int feed_data(const uint8_t *p,unsigned len){
    while(len && !gh.headers){
        if(gh.used>=sizeof gh.head-1 || !*p)return 0;
        gh.head[gh.used++]=*p++;len--;
        if(gh.used>=4 && !memcmp(gh.head+gh.used-4,"\r\n\r\n",4)){
            if(strncmp(gh.head,"HTTP/1.1 200 ",13) && strncmp(gh.head,"HTTP/1.0 200 ",13))return 0;
            gh.headers=1;gh.used=0;
        }
    }
    if(!len)return 1;
#ifndef FEED_TEST
    if(gh.job==LD_INSTALL)return ld_append(p,len);
    if(gh.job==DISC_PATCH){
        unsigned prefix=64;
        if(len>BUNDLE_SIZE+prefix-gh.used)return 0;
        if(gh.used<prefix){
            unsigned n=prefix-gh.used;if(n>len)n=len;
            memcpy(patch_sig+gh.used,p,n);gh.used+=n;len-=n;p+=n;
        }
        if(len)memcpy(banks[current^1]+gh.used-prefix,p,len);
        gh.used+=len;return 1;
    }
#endif
    if(gh.job==FEED_CHECK || gh.job==LD_CHECK || gh.job==LD_CHANNEL || gh.job==DISC_INDEX){
        if(len>512-gh.used)return 0;
        memcpy(gh.index+gh.used,p,len);gh.used+=len;return 1;
    }
    if(gh.job==FEED_PATCH){
        if(len>feeds.seen.bytes-gh.used)return 0;
        // The paired updater is idle. Its two sector buffers hold the small test patch.
        while(len){
            unsigned off=gh.used%4096,n=4096-off;
            if(n>len)n=len;
            memcpy((gh.used<4096?ota.header:ota.sector)+off,p,n);
            gh.used+=n;p+=n;len-=n;
        }
        return 1;
    }
    if(len>feeds.seen.size-gh.used || ota_busy() || !ota.enabled || ota.trial)return 0;
    if(!gh.used && !cache_write(ota.dest,NULL,4096))return 0;
    while(len){
        unsigned off=gh.used%4096,n=4096-off;
        if(n>len)n=len;
        uint8_t *page=gh.used<4096?ota.header:ota.sector;
        if(!off)memset(page,0xff,4096);
        memcpy(page+off,p,n);gh.used+=n;p+=n;len-=n;
        if(gh.used>4096 && (!(gh.used%4096) || gh.used==feeds.seen.size)){
            if(ota_busy() || !ota_store((gh.used-1)&~4095u,page))return 0;
        }
    }
    return 1;
}
static int feed_install(void){
    feed_record next=feeds;
    if(ota_busy() || gh.used!=next.seen.size || ota.trial || !ota.enabled ||
       little(ota.header+OTA_IMAGE+12)!=0x10000 || ota.version==UINT32_MAX)return 0;
    // Verify the original signed application before applying the ROM trial counter.
    mbedtls_sha256_context ctx;uint8_t digest[32];
    mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0) && !mbedtls_sha256_update(&ctx,ota.header,4096) &&
        !mbedtls_sha256_update(&ctx,cache_at(ota.dest+4096),gh.used-4096) &&
        !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,next.seen.hash,32);
    mbedtls_sha256_free(&ctx);
    if(!ok || little(ota.header+OTA_IMAGE)!=0xffffded3 ||
       little(ota.header+OTA_IMAGE+4)!=0x90210142 || little(ota.header+OTA_IMAGE+8)!=0x248)return 0;
    next.attempt=next.seen.generation;next.trial=ota.version+1;
    memcpy(ota.header+OTA_IMAGE+12,&next.trial,4);
    if(ota_busy() || !feed_save(next,NULL) || ota_busy() || !ota_store(0,ota.header))return 0;
    panel_message("FIRMWARE VERIFIED","TRIAL REBOOT");
    if(rom_reboot(REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE,100,XIP_BASE+ota.dest,0))return 0;
    for(;;)tight_loop_contents();
}
#ifndef FEED_TEST
static void feed_complete(void){
    feed_record next=feeds;
    if(gh.job==DISC_INDEX || gh.job==LD_CHANNEL){
        feed_entry channel={0};
        if(!feed_decode(gh.index,gh.used,&channel) || !verified_tag[0]){
            feed_end("Invalid release channel");return;
        }
        if(gh.job==LD_CHANNEL){
            strcpy(loader_tag,verified_tag);
            feed_end("Checking loader");feed_begin(LD_CHECK,false);
        }else{
            strcpy(disc_tag,verified_tag);disc_status=3;
            feed_end("Patch channel verified");
        }
        return;
    }
    if(gh.job==DISC_PATCH){
        uint8_t *data=banks[current^1],hash[32],pub[65];
        unsigned n=gh.used>=64?gh.used-64:0;
        int valid=package_shape(data,n) && !mbedtls_sha256(data,n,hash,0);
        if(valid){
            const char *key=sources.items[gh.source].key;
            valid=*key?(feed_from_hex(key,pub,65) && source_signature(pub,hash,patch_sig)):device_signature(hash,patch_sig);
        }
        if(valid){
            memset(data+n,0,BUNDLE_SIZE-n);disc_status=1;
            disc_label=sources.items[gh.source].official?"github":"http";
        }
        feed_end(valid?"Patch verified":"Patch rejected");return;
    }
    if(gh.job==LD_CHECK){
        if(gh.used!=sizeof ld_offer){feed_end("Incomplete loader index");return;}
        memcpy(&ld_offer,gh.index,sizeof ld_offer);
        if(!ld_allowed(&ld_offer)){feed_end("Loader signature or release rejected");return;}
        bool automatic=gh.automatic;
        feed_end("Loader checked");
        if(ld_available && ld_offer.generation==ld_active.generation){
            feed_status="Loader already current";return;
        }
        ld_ready=1;ld_choices[selected_source]=ld_offer;
        if(automatic && !ld_restart && ld_prepare())feed_begin(LD_INSTALL,true);
    }else if(gh.job==LD_INSTALL){
        ld_restart=ld_commit();
        feed_end(ld_restart?"Loader installed. Restart the Pico.":"Loader rejected. Using bundled loader.");
        if(ld_restart)panel_message("LOADER INSTALLED","RESTART PICO");
    }else if(gh.job==FEED_CHECK){
        feed_entry e={0};
        if(!feed_decode(gh.index,gh.used,&e)){feed_end("Invalid signature, release or generation");return;}
        if(sources.items[gh.source].official){
            if(!verified_tag[0]){feed_end("Missing release tag");return;}
            strcpy(firmware_tag,verified_tag);
        }
        next.seen=e;
        bool automatic=gh.automatic;
        feed_end("Verified");feed_offer=1;
        if(automatic){
            if(feed_fw_available(&e) && feeds.attempt!=e.generation){
                feeds.seen=e;auto_next=-1;feed_begin(FEED_FW,true);
            }else auto_next=-1;
        }else {manual_entry=e;fw_choices[selected_source]=e;}
    }else if(gh.job==FEED_PATCH){
        next.length=next.seen.bytes;
        uint8_t *buf=malloc(next.length);
        if(!buf || gh.used!=next.length){free(buf);feed_end("Incomplete patch");return;}
        memcpy(buf,ota.header,gh.used>4096?4096:gh.used);
        if(gh.used>4096)memcpy(buf+4096,ota.sector,gh.used-4096);
        memcpy(next.sha,next.seen.digest,32);next.version=next.seen.patch;
        int ok=feed_hash(buf,gh.used,next.sha) && !memcmp(buf+16,next.seen.disc,32) &&
            little(buf+8)==gh.used && feed_save(next,buf);
        free(buf);feed_end(ok?"Patch installed":"Patch rejected");
    }else{
        feed_install();
        feed_end("Firmware rejected. No reboot.");
    }
}
static void feed_poll(bool online){
    if(!gh.job)return;
    int lookup=gh.job>=DISC_PATCH;
    if(!online || active || desired || (!lookup && (package_state==PKG_REQUEST || updater.running)) ||
       (lookup && (package_state!=PKG_REQUEST || !updater.package)) || ota.trial || ota.size || ota.waiting ||
       (gh.automatic && loader_seen) || gh.failed || sys_now()-gh.start>((gh.job==FEED_CHECK || gh.job==LD_CHECK || gh.job==LD_CHANNEL)?18000u:180000u)){
        feed_end("Stopped. Check network, free memory and adapter activity.");return;
    }
    if(gh.endpoint.tls && !dc_clock){
        if(!gh.clock && !sntp_enabled()){
            gh.clock=true;sntp_setoperatingmode(SNTP_OPMODE_POLL);
            sntp_setservername(0,"time.google.com");sntp_init();
        }
        return;
    }
    if(gh.clock){sntp_stop();gh.clock=false;}
    if(gh.queue){
        struct pbuf *p=gh.queue;unsigned n=p->len;
        int ok=feed_data(p->payload,n);
        gh.queue=pbuf_free_header(p,n);
        if(gh.pcb)altcp_recved(gh.pcb,n);
        if(!ok)feed_end("Bad response or flash error");
        return;
    }
    if(gh.eof){
        if(!gh.headers)feed_end("Missing HTTP response");
        else feed_complete();
        return;
    }
    if(gh.pcb || gh.pending)return;
    if(!gh.ready){
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        gh.pending=true;
        err_t err=dns_gethostbyname(gh.endpoint.host,&gh.ip,feed_dns,(void*)(uintptr_t)++gh.token);
        if(err==ERR_INPROGRESS)return;
        gh.pending=false;
        if(err){gh.failed=true;return;}
        gh.ready=true;
    }
    if(!direct_unicast(&gh.ip)){gh.failed=true;return;}
    if(!gh.endpoint.tls){
        if(!ip4_addr_netcmp(&gh.ip,netif_ip4_addr(netif_default),netif_ip4_netmask(netif_default)) ||
           ip_addr_cmp(&gh.ip,&game_ip) || !(gh.pcb=altcp_tcp_new_ip_type(IPADDR_TYPE_V4))){
            gh.failed=true;return;
        }
        altcp_err(gh.pcb,feed_err);altcp_recv(gh.pcb,feed_rx);
        if(altcp_connect(gh.pcb,&gh.ip,gh.endpoint.port,feed_connect)!=ERR_OK)gh.failed=true;
        return;
    }
    if(compat_private(gh.ip.addr)){gh.failed=true;return;}
    gh.tls=altcp_tls_create_config_client(redirect_ca,sizeof redirect_ca);
    if(!gh.tls || !(gh.pcb=altcp_tls_new(gh.tls,IPADDR_TYPE_V4))){gh.failed=true;return;}
    altcp_err(gh.pcb,feed_err);altcp_recv(gh.pcb,feed_rx);
    if(mbedtls_ssl_set_hostname(altcp_tls_context(gh.pcb),gh.endpoint.host) ||
       altcp_connect(gh.pcb,&gh.ip,gh.endpoint.port,feed_connect)!=ERR_OK)gh.failed=true;
}
// Stay inside the existing menu request window. No HTTP operation
// may continue writing to the package bank after a fallback or a new query.
static int package_lookup(int online,int first){
    if(first){
        if(gh.job)feed_end("Game launch");
        if(fetch.running)rule_finish(2000);
        disc_index=-1;disc_status=-1;
    }
    if(!online || sys_now()-updater.started>4450){
        if(gh.job>=DISC_PATCH)feed_end("Patch timeout");
        return 0;
    }
    if(gh.job){
        if(gh.job<DISC_PATCH)return 0;
        if(sys_now()-updater.started>=disc_deadline){
            feed_end("Source timeout");disc_status=-1;
        }
        else return -1;
    }
    if(disc_status==1)return 1;
    if(disc_status==3){disc_status=0;feed_begin(DISC_PATCH,false);return -1;}
    disc_index=next_source(disc_index+1,0);
    if(disc_index<0)return 0;
    selected_source=disc_index;
    unsigned elapsed=sys_now()-updater.started,remaining=1;
    if(elapsed>=4450u)return 0;
    for(unsigned j=disc_index+1;j<sources.count;j++)remaining+=sources.items[j].enabled;
    disc_deadline=elapsed+(4450u-elapsed)/remaining;
    int official=sources.items[disc_index].official;
    disc_status=0;feed_begin(official?DISC_INDEX:DISC_PATCH,false);
    return -1;
}
#endif
