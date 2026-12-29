#pragma once
#include "feed_store.h"
static int github_first(void){return feeds.first && feed_match();}
#define FEED_HOST "raw.githubusercontent.com"
#define FEED_ROOT "/eaudunord/Maple2WiFi/refs/heads/patch-test/"
enum { FEED_CHECK=1,FEED_PATCH,FEED_FW };
static struct {
    struct altcp_tls_config *tls;
    struct altcp_pcb *pcb;
    struct pbuf *queue;
    ip_addr_t ip;
    unsigned job,start,used,headers,stamp,token;
    bool pending,ready,failed,eof,clock,automatic;
    char path[96],index[513],head[2049];
} gh;
static int feed_offer;
static const char *feed_status="Ready to check";
#ifndef FEED_TEST
static void feed_end(const char *status){
    if(gh.clock)sntp_stop();
    if(gh.pcb){
        altcp_err(gh.pcb,NULL);altcp_recv(gh.pcb,NULL);
        altcp_abort(gh.pcb);
    }
    if(gh.queue)pbuf_free(gh.queue);
    if(gh.tls)altcp_tls_free_config(gh.tls);
    unsigned token=gh.token;
    memset(&gh,0,sizeof gh);gh.token=token;gh.stamp=sys_now();
    feed_status=status;
}
static void feed_begin(unsigned job,bool automatic){
    gh.job=job;gh.automatic=automatic;gh.start=sys_now();
    if(job==FEED_CHECK){
        feed_offer=0;
        strcpy(gh.path,"device.txt");
        feed_status="Checking GitHub";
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
    char query[384];
    int n=snprintf(query,sizeof query,"GET " FEED_ROOT "%s HTTP/1.0\r\nHost: " FEED_HOST
        "\r\nAccept-Encoding: identity\r\nConnection: close\r\nUser-Agent: Maple2WiFi\r\n\r\n",gh.path);
    if(err || mbedtls_ssl_get_verify_result(altcp_tls_context(c)) ||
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
    if(gh.job==FEED_CHECK){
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
    panel_message("GITHUB VERIFIED","TRIAL REBOOT");
    if(rom_reboot(REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE,100,XIP_BASE+ota.dest,0))return 0;
    for(;;)tight_loop_contents();
}
#ifndef FEED_TEST
static void feed_complete(void){
    feed_record next=feeds;
    if(gh.job==FEED_CHECK){
        feed_entry e={0};
        if(!feed_decode(gh.index,gh.used,&e)){feed_end("Invalid signature, release or generation");return;}
        next.seen=e;
        if(!feed_save(next,NULL)){feed_end("Cannot save release history");return;}
        bool automatic=gh.automatic;
        feed_end("Verified");feed_offer=1;
        if(automatic && feeds.automatic==1 && e.fw!=feeds.installed && feeds.attempt!=e.generation)
            feed_begin(FEED_FW,true);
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
    if(!online || active || desired || package_state==PKG_REQUEST || updater.running || ota.trial || ota.size || ota.waiting ||
       (gh.automatic && loader_seen) || gh.failed || sys_now()-gh.start>180000u){
        feed_end("Stopped. Check network, free memory and adapter activity.");return;
    }
    if(!dc_clock){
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
        err_t err=dns_gethostbyname(FEED_HOST,&gh.ip,feed_dns,(void*)(uintptr_t)++gh.token);
        if(err==ERR_INPROGRESS)return;
        gh.pending=false;
        if(err){gh.failed=true;return;}
        gh.ready=true;
    }
    if(!direct_unicast(&gh.ip) || compat_private(gh.ip.addr)){gh.failed=true;return;}
    gh.tls=altcp_tls_create_config_client(redirect_ca,sizeof redirect_ca);
    if(!gh.tls || !(gh.pcb=altcp_tls_new(gh.tls,IPADDR_TYPE_V4))){gh.failed=true;return;}
    altcp_err(gh.pcb,feed_err);altcp_recv(gh.pcb,feed_rx);
    if(mbedtls_ssl_set_hostname(altcp_tls_context(gh.pcb),FEED_HOST) ||
       altcp_connect(gh.pcb,&gh.ip,443,feed_connect)!=ERR_OK)gh.failed=true;
}
#endif
