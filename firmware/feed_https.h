#pragma once
#include "feed_store.h"
#include "feed_http.h"
#if !defined(FEED_TEST) && !defined(PAIR_TEST)
#include "lwip/altcp_tcp.h"
_Static_assert(TCP_WND >= MBEDTLS_SSL_IN_CONTENT_LEN + 512 + TCP_WND_UPDATE_THRESHOLD,
               "TCP window too small for a complete TLS record");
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
enum { FEED_CHECK=1,FEED_PATCH,FEED_FW,LD_CHECK,LD_INSTALL,LD_CHANNEL,SOURCE_INFO,DISC_PATCH,DISC_INDEX };
static struct {
    struct altcp_tls_config *tls;
    struct altcp_pcb *pcb;
    struct pbuf *queue;
    ip_addr_t ip;
    unsigned job,start,used,headers,stamp,token;
    bool pending,ready,failed,eof,clock,automatic,pair,sent,committed,review;
    const char *error;
    source_url endpoint;
    unsigned source;
    char root[96],path[96],index[1025],target[1025];
    unsigned hops,progress;
    source_http http;
} gh;
#ifdef FEED_TEST
#define fw_target (feeds.seen)
#else
static feed_entry fw_target;
#endif
static int feed_offer;
static const char *feed_status="Ready to check";
static unsigned selected_source;
#ifndef FEED_TEST
static int auto_next=-1;
// Discovery is read-only. It never edits the configured sources or their keys.
static char discovery[1025];
static int discover_source(const char *url){
    if(gh.job || strlen(url)>192 || !parse_url(url,&gh.endpoint))return 0;
    discovery[0]=0;
    snprintf(gh.target,sizeof gh.target,"%ssource.json",gh.endpoint.path);
    gh.endpoint.path=NULL;
    gh.job=SOURCE_INFO;gh.progress=gh.start=sys_now();
    feed_offer=ld_ready=0;feed_status="Checking source";
    return 1;
}
static char firmware_tag[49],loader_tag[49],disc_tag[49];
static int disc_index,disc_status;
static unsigned disc_deadline;
static uint8_t patch_sig[64];
static patch_rules patch_policy;
static int policy_patch;
static int disc_policy_ok(void){
#ifdef M2W_LOADER_BUS
    unsigned seq=boot_seq,origin=boot_source,boot=boot_release;
    if((seq&1) || seq!=boot_seq)return 0;
#else
    unsigned origin=2,boot=ld_active.release;
#endif
    if(!policy_patch)return same_owner(&installed.fw,&(release_owner){0}) &&
        (origin!=2 || same_owner(&installed.loader,&(release_owner){0}));
    return patch_accepts(&patch_policy,M2W_FEED_RELEASE,origin,boot,ld_available?ld_active.release:0);
}
static feed_entry manual_entry,fw_choices[SOURCE_COUNT];
static loader_manifest ld_choices[SOURCE_COUNT];
static release_owner fw_owners[SOURCE_COUNT],ld_owners[SOURCE_COUNT];
static const char *disc_label;
#endif
#ifndef FEED_TEST
#ifndef PAIR_TEST
static void feed_disconnect(void){
    if(gh.pcb){
        altcp_err(gh.pcb,NULL);altcp_recv(gh.pcb,NULL);
        altcp_abort(gh.pcb);
    }
    if(gh.queue)pbuf_free(gh.queue);
    if(gh.tls)altcp_tls_free_config(gh.tls);
    gh.pcb=NULL;gh.queue=NULL;gh.tls=NULL;
    gh.pending=gh.ready=gh.failed=gh.eof=gh.sent=false;
}
#endif
static void feed_end(const char *status){
    static char failure[112];
    if(gh.error)status=gh.error;
    if(gh.job==FEED_FW && !gh.automatic){
        snprintf(failure,sizeof failure,"%s at %u/%u bytes. No restart.",status,
            gh.headers?gh.used:0,fw_target.size);
        status=failure;
    }
    if(gh.automatic && (gh.job==FEED_CHECK || gh.job==FEED_FW || gh.pair))
        auto_next=next_source(gh.source+1,1);
    if(gh.job>=DISC_PATCH && !disc_status)disc_status=-1;
    if(gh.clock)sntp_stop();
    feed_disconnect();
    unsigned token=gh.token,stamp=gh.stamp;
    if(gh.job==LD_CHECK || gh.job==LD_INSTALL)ld_stamp=sys_now();
    else if(gh.job<DISC_PATCH && gh.job!=SOURCE_INFO)stamp=sys_now();
    memset(&gh,0,sizeof gh);gh.token=token;gh.stamp=stamp;
    feed_status=status;
}
static void feed_begin(unsigned job,bool automatic){
    gh.job=job;gh.automatic=automatic;gh.progress=gh.start=sys_now();
    gh.source=selected_source;
    if(selected_source>=sources.count || !parse_url(sources.items[selected_source].url,&gh.endpoint)){
        feed_end("Invalid source");return;
    }
    if(sources.items[selected_source].official){
        const char *tag=(job==FEED_FW || gh.pair)?firmware_tag:job==DISC_PATCH?disc_tag:
            (job==LD_CHECK || job==LD_INSTALL)?loader_tag:NULL;
        if(tag){
            if(!release_path(gh.root,sizeof gh.root,tag)){feed_end("Check channel first");return;}
            gh.endpoint.path=gh.root;
        }
    }
    if(job==DISC_PATCH){
        policy_patch=0;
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
        const uint8_t *hash=fw?fw_target.hash:feeds.seen.digest;
        char hex[65];
        for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",hash[i]);
        snprintf(gh.path,sizeof gh.path,"%s/%s.%s",fw?"firmware":"packages",hex,fw?"bin":"m2w");
        feed_status=fw?"Downloading firmware":"Downloading patch";
    }
    snprintf(gh.target,sizeof gh.target,"%s%s",gh.endpoint.path,gh.path);
}
#ifndef PAIR_TEST
static void feed_dns(const char *host,const ip_addr_t *ip,void *arg){
    if(!gh.pending || (uintptr_t)arg!=gh.token)return;
    gh.pending=false;
    if(!ip){gh.error="DNS lookup failed";gh.failed=true;return;}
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
        gh.error="Download buffer full";gh.failed=true;pbuf_free(p);
    }else if(gh.queue)pbuf_cat(gh.queue,p);
    else gh.queue=p;
    return ERR_OK;
}
static err_t feed_connect(void *arg,struct altcp_pcb *c,err_t err){
    char query[1280];
    int n=snprintf(query,sizeof query,"GET %s HTTP/1.1\r\nHost: %s:%u"
        "\r\nAccept-Encoding: identity\r\nConnection: close\r\nUser-Agent: Maple2WiFi\r\n\r\n",
        gh.target,gh.endpoint.host,gh.endpoint.port);
    if(err || n<1 || n>=sizeof query || (gh.endpoint.tls && mbedtls_ssl_get_verify_result(altcp_tls_context(c))) ||
       altcp_write(c,query,n,TCP_WRITE_FLAG_COPY)!=ERR_OK)gh.failed=true;
    else{gh.sent=true;altcp_output(c);}
    return ERR_OK;
}
#endif
#endif
static int feed_failure(const char *reason){gh.error=reason;return 0;}
static int feed_body(const uint8_t *p,unsigned len){
    if(!len)return 1;
#ifndef FEED_TEST
    if(gh.job==LD_INSTALL)return ld_append(p,len) || feed_failure("Loader size or flash write error");
    if(gh.job==DISC_PATCH){
        // Probe eight bytes after the signature. A policy is part of the
        // signed message, but never part of the Dreamcast package itself.
        while(len && gh.used<72){
            if(gh.used<64)patch_sig[gh.used]=*p;
            else banks[current^1][gh.used-64]=*p;
            p++;len--;gh.used++;
            if(gh.used==72 && !memcmp(banks[current^1],"M2WREQ01",8)){
                policy_patch=1;memcpy(&patch_policy,banks[current^1],8);
            }
        }
        unsigned prefix=64+(policy_patch?sizeof patch_policy:0);
        if(policy_patch && gh.used<prefix){
            unsigned n=prefix-gh.used;if(n>len)n=len;
            memcpy((uint8_t*)&patch_policy+gh.used-64,p,n);gh.used+=n;len-=n;p+=n;
        }
        if(len>BUNDLE_SIZE+prefix-gh.used)return 0;
        if(len)memcpy(banks[current^1]+gh.used-prefix,p,len);
        gh.used+=len;return 1;
    }
#endif
    if(gh.job==SOURCE_INFO || gh.job==FEED_CHECK || gh.job==LD_CHECK || gh.job==LD_CHANNEL || gh.job==DISC_INDEX){
        if(len>1024-gh.used)return 0;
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
    if(len>fw_target.size-gh.used)return feed_failure("Firmware larger than signed size");
    if(ota_busy() || !ota.enabled || ota.trial)return feed_failure("OTA busy during download");
    if(!gh.used && !cache_write(ota.dest,NULL,4096))return feed_failure("Flash erase failed");
    while(len){
        unsigned off=gh.used%4096,n=4096-off;
        if(n>len)n=len;
        uint8_t *page=gh.used<4096?ota.header:ota.sector;
        if(!off)memset(page,0xff,4096);
        memcpy(page+off,p,n);gh.used+=n;p+=n;len-=n;
        if(gh.used>4096 && (!(gh.used%4096) || gh.used==fw_target.size)){
            if(ota_busy())return feed_failure("Maple busy during flash write");
            if(!ota_store((gh.used-1)&~4095u,page))return feed_failure("Sector write or readback failed");
        }
    }
    return 1;
}
#include "feed_response.h"
// Machine-readable build contract for the offline publisher.
static const volatile struct {char magic[8];uint32_t release,minimum;} pair_contract={
    "M2WPAIR1",M2W_FEED_RELEASE,M2W_MIN_LOADER
};
// Read back the signed application contract from the inactive bank.
// The marker is aligned in the image's read-only data after sector zero.
static int feed_contract(const feed_entry *entry){
    const uint8_t *app=cache_at(ota.dest);
    uint8_t marker[8];
    for(unsigned i=0;i<sizeof marker;i++)marker[i]=pair_contract.magic[i];
    for(unsigned pos=4096;pos+16<=entry->size;pos+=4){
        if(little(app+pos)!=little(marker) || little(app+pos+4)!=little(marker+4))continue;
        return little(app+pos+8)==entry->fw &&
               little(app+pos+12)==(feed_paired(entry)?entry->minimum_loader:0);
    }
    return !feed_paired(entry); // Published M2W2 installers predate the contract.
}
static void web_trial_notice(void);
static int feed_install(void){
    feed_record next=feeds;
    next.seen=fw_target;
    if(gh.used!=next.seen.size)return feed_failure("Incomplete firmware download");
    if(ota_busy() || ota.trial || !ota.enabled ||
       little(ota.header+OTA_IMAGE+12)!=0x10000 || ota.version==UINT32_MAX)return feed_failure("OTA busy or invalid firmware version");
    // Verify the original signed application before applying the ROM trial counter.
    mbedtls_sha256_context ctx;uint8_t digest[32];
    mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0) && !mbedtls_sha256_update(&ctx,ota.header,4096) &&
        !mbedtls_sha256_update(&ctx,cache_at(ota.dest+4096),gh.used-4096) &&
        !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,next.seen.hash,32);
    mbedtls_sha256_free(&ctx);
    if(!ok || little(ota.header+OTA_IMAGE)!=0xffffded3 ||
       little(ota.header+OTA_IMAGE+4)!=0x90210142 || little(ota.header+OTA_IMAGE+8)!=0x248)return feed_failure("Firmware hash or header mismatch");
#ifndef FEED_TEST
    if(!feed_contract(&next.seen))return feed_failure("Firmware loader requirement mismatch");
    if(feed_paired(&next.seen)){
        loader_manifest h;uint8_t slots[LD_FLASH_PAGES];
        if(!ld_pair_map(ota.dest==8192?LD_A:LD_B,ota.version+1,next.seen.minimum_loader,
                        next.seen.fw,&h,slots) || !feed_hash(&h,sizeof h,next.seen.loader_hash))
            return feed_failure("Staged loader readback failed");
    }
#endif
    next.attempt=next.seen.generation;next.trial=ota.version+1;
    memcpy(ota.header+OTA_IMAGE+12,&next.trial,4);
    release_book book=installed;
    next.length=0;
    if(!remember(&book,0,&offer_fw,next.seen.generation,next.seen.fw,next.seen.hash) ||
       !declaration_ok(&book,0,&offer_fw,next.seen.generation,&next.seen,sizeof next.seen,1))
        return feed_failure("Publisher history full");
    book.attempt=publisher(&offer_fw);
#ifndef FEED_TEST
    if(feed_paired(&next.seen)){
        if(!ld_record(&book))return feed_failure("Loader history full");
        book.pair=offer_ld;
    }
#endif
    if(ota_busy() || !save_book(next,NULL,&book))return feed_failure("Cannot save trial settings");
    if(ota_busy() || !ota_store(0,ota.header)){
        feed_recover(ota.version);return feed_failure("Cannot commit firmware header");
    }
    panel_message("FIRMWARE VERIFIED","TRIAL REBOOT");
    if(!gh.automatic){
        gh.committed=true;
        web_trial_notice();
        gh.committed=false;
    }
    if(rom_reboot(REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE,100,XIP_BASE+ota.dest,0))return feed_failure("ROM rejected trial reboot");
    for(;;)tight_loop_contents();
}
#ifndef FEED_TEST
static void start_firmware(const feed_entry *entry,bool automatic){
    fw_target=*entry;
    auto_next=-1;feed_offer=ld_ready=0;
    gh.pair=feed_paired(entry);
    feed_begin(gh.pair?LD_CHECK:FEED_FW,automatic);
}
static void feed_complete(void){
    feed_record next=feeds;
    if(gh.job==SOURCE_INFO){
        if(!gh.used || memchr(gh.index,0,gh.used)){feed_end("Invalid source.json");return;}
        memcpy(discovery,gh.index,gh.used);discovery[gh.used]=0;
        feed_end("Source received");return;
    }
    if(gh.job==DISC_INDEX || gh.job==LD_CHANNEL){
        feed_entry channel={0};
        source_item channel_source=sources.items[gh.source];
        if(gh.job==LD_CHANNEL)channel_source.automatic=0;
        if(!decode_channel(gh.index,gh.used,&channel,&channel_source,1) || !verified_tag[0]){
            feed_end(feed_reason?feed_reason:"Invalid release channel");return;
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
        unsigned prefix=64+(policy_patch?sizeof patch_policy:0),n=gh.used>prefix?gh.used-prefix:0;
        mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
        int valid=n && package_shape(data,n) && signing_key(&sources.items[gh.source],ALLOW_PATCH,pub) &&
            !mbedtls_sha256_starts(&ctx,0) && (!policy_patch ||
            !mbedtls_sha256_update(&ctx,(const uint8_t*)&patch_policy,sizeof patch_policy)) &&
            !mbedtls_sha256_update(&ctx,data,n) && !mbedtls_sha256_finish(&ctx,hash) &&
            source_signature(pub,hash,patch_sig) && disc_policy_ok();
        mbedtls_sha256_free(&ctx);
        if(valid){
            memset(data+n,0,BUNDLE_SIZE-n);disc_status=1;
            disc_provider=sources.items[gh.source].name;
            disc_label=sources.items[gh.source].official?"github":"http";
        }
        feed_end(valid?"Patch verified":"Patch rejected");return;
    }
    if(gh.job==LD_CHECK){
        if(gh.used<sizeof ld_offer){feed_end("Incomplete loader index");return;}
        memcpy(&ld_offer,gh.index,sizeof ld_offer);
        const uint8_t *extension=(const uint8_t*)gh.index+sizeof ld_offer;
        unsigned extra=gh.used-sizeof ld_offer;
        int trusted=ld_policy(extension,extra,&sources.items[gh.source]);
        // A paired channel pins the exact descriptor. A different signer also
        // needs independent loader permission. Never follow a dependency URL.
        if(!trusted && gh.pair && extra && feed_hash(&ld_offer,sizeof ld_offer,fw_target.loader_hash))
            trusted=ld_policy(extension,extra,NULL);
        if(!trusted){feed_end("Loader signature, policy or permission rejected");return;}
        if(gh.automatic && !same_owner(&offer_ld,&installed.loader)){
            feed_end("Manual approval required to switch loader publisher or channel");return;
        }
        if(gh.pair){
            if(gh.review){
                const char *problem=ld_pair_issue(&fw_target);
                feed_end(problem?problem:"Verified pair");
                if(!problem){
                    manual_entry=fw_choices[selected_source]=fw_target;
                    fw_owners[selected_source]=offer_fw;feed_offer=1;
                }
                return;
            }
            if(!ld_prepare_pair(&fw_target)){
                feed_end("Required loader incompatible, invalid or insufficient storage");return;
            }
            bool automatic=gh.automatic;
            feed_end("Downloading required loader");
            auto_next=-1;gh.pair=true;feed_begin(LD_INSTALL,automatic);return;
        }
        const char *issue=release_check(1,&offer_ld,ld_offer.generation,ld_offer.release,ld_offer.rollback,ld_offer.image_sha);
        if(issue || !ld_allowed(&ld_offer)){feed_end(issue?issue:"Older or conflicting loader release");return;}
        bool automatic=gh.automatic;
        feed_end("Loader checked");
        if(ld_available && same_owner(&offer_ld,&installed.loader) && ld_offer.generation==ld_active.generation){
            feed_status="Loader already current";return;
        }
        if((offer_ld.rules.protocol || installed.fw.rules.protocol) &&
           !ld_matches(&installed.fw,M2W_FEED_RELEASE,&offer_ld,&ld_offer)){
            feed_status="Incompatible firmware publisher or version";return;
        }
        ld_ready=1;ld_choices[selected_source]=ld_offer;ld_owners[selected_source]=offer_ld;
        if(automatic && same_owner(&offer_ld,&installed.loader) && !ld_restart && ld_prepare())feed_begin(LD_INSTALL,true);
    }else if(gh.job==LD_INSTALL){
        if(gh.pair){
            if(!ld_commit()){feed_end("Required loader failed verification");return;}
            bool automatic=gh.automatic;
            feed_end("Downloading firmware");auto_next=-1;feed_begin(FEED_FW,automatic);return;
        }
        bool manual=!gh.automatic;
        ld_restart=ld_commit();
        feed_end(ld_restart?"Loader installed. Restart the Pico.":"Loader rejected. Using bundled loader.");
        if(ld_restart && !manual)panel_message("LOADER INSTALLED","RESTART PICO");
    }else if(gh.job==FEED_CHECK){
        feed_entry e={0};
        if(!decode_channel(gh.index,gh.used,&e,&sources.items[gh.source],0)){feed_end(feed_reason);return;}
        if(!feed_paired(&e) && !same_owner(&offer_fw,&installed.fw)){
            feed_end("Switching firmware publisher requires a paired release");return;
        }
        if(feed_paired(&e) && !(permissions(&sources.items[gh.source])&ALLOW_LOADER)){
            feed_end("Required loader not authorized for this source");return;
        }
        if(sources.items[gh.source].official){
            if(!verified_tag[0]){feed_end("Missing release tag");return;}
            strcpy(firmware_tag,verified_tag);
        }
        if(gh.review && feed_paired(&e) && feed_fw_available(&e)){
            feed_end("Checking required loader");
            fw_target=e;gh.pair=gh.review=true;feed_begin(LD_CHECK,false);
            return;
        }
        next.seen=e;
        bool automatic=gh.automatic;
        feed_end("Verified");feed_offer=1;
        if(automatic){
            if(same_owner(&offer_fw,&installed.fw) && feed_fw_available(&e) &&
               (feeds.attempt!=e.generation || !id_equal(installed.attempt,publisher(&offer_fw)))){
                start_firmware(&e,true);
            }else if(!same_owner(&offer_fw,&installed.fw))auto_next=next_source(selected_source+1,1);
            else auto_next=-1;
        }else {manual_entry=e;fw_choices[selected_source]=e;fw_owners[selected_source]=offer_fw;}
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
#ifndef PAIR_TEST
// altcp parses and owns its certificate chain. Reuse the public roots
// already shipped for DCNow without keeping another PEM copy in flash.
static struct altcp_tls_config *feed_tls_config(void){
    if(gh.job!=SOURCE_INFO && sources.items[gh.source].official && !gh.hops)
        return altcp_tls_create_config_client(redirect_ca,sizeof redirect_ca);
    size_t n=sizeof redirect_ca-1+sizeof dc_root;
    unsigned char *pem=malloc(n);
    if(!pem)return NULL;
    memcpy(pem,redirect_ca,sizeof redirect_ca-1);
    memcpy(pem+sizeof redirect_ca-1,dc_root,sizeof dc_root);
    struct altcp_tls_config *tls=altcp_tls_create_config_client(pem,n);
    free(pem);
    return tls;
}
static void feed_poll(bool online){
    if(!gh.job)return;
    int lookup=gh.job>=DISC_PATCH;
    if(gh.failed){
        feed_end(gh.headers?"Transfer interrupted":gh.endpoint.tls?
            "HTTPS failed. Check host, TLS 1.2 and certificate chain":"HTTP connection failed");
        return;
    }
    if(gh.endpoint.tls && !dc_clock && sys_now()-gh.start>18000u){
        feed_end("Clock sync timed out before HTTPS");return;
    }
    if(sys_now()-gh.progress>30000u){
        feed_end(gh.headers?"Download stalled":"No HTTP response");return;
    }
    if(sys_now()-gh.start>((gh.job==SOURCE_INFO || gh.job==FEED_CHECK || gh.job==LD_CHECK || gh.job==LD_CHANNEL)?18000u:180000u)){
        feed_end(gh.pending?"DNS lookup timed out":!gh.sent?
            (gh.endpoint.tls?"Connection or TLS handshake timed out":"Connection timed out"):
            gh.headers?"Response body timed out":"HTTP headers timed out");return;
    }
    if(!online || active || desired || (!lookup && (package_state==PKG_REQUEST || updater.running)) ||
       (lookup && (package_state!=PKG_REQUEST || !updater.package)) || ota.trial || ota.size || ota.waiting ||
       (gh.automatic && loader_seen)){
        feed_end(online?"Adapter busy":"Network offline");return;
    }
    if(gh.endpoint.tls && !dc_clock){
        if(!gh.clock && !sntp_enabled()){
            gh.clock=true;sntp_setoperatingmode(SNTP_OPMODE_POLL);
            sntp_setservername(0,"time.google.com");sntp_init();
        }
        return;
    }
    if(gh.clock){
        sntp_stop();gh.clock=false;
        // Give short metadata checks their full budget after clock sync.
        if(gh.job==SOURCE_INFO || gh.job==FEED_CHECK || gh.job==LD_CHECK || gh.job==LD_CHANNEL)
            gh.start=gh.progress=sys_now();
    }
    if(gh.queue){
        struct pbuf *p=gh.queue;unsigned n=p->len;
        int ok=feed_data(p->payload,n);
        gh.queue=pbuf_free_header(p,n);
        if(gh.pcb)altcp_recved(gh.pcb,n);
        gh.progress=sys_now();
        if(!ok)feed_end("Invalid response or flash error");
        else if(gh.http.phase==H_MOVE){
            if(!feed_redirect())feed_end("Redirect failed");
            else feed_disconnect();
        }else if(!gh.queue && feed_finished())feed_complete();
        return;
    }
    if(gh.eof){
        if(feed_finished())feed_complete();
        else feed_end(gh.headers?"Incomplete HTTP body":"Incomplete HTTP headers");
        return;
    }
    if(gh.pcb || gh.pending)return;
    if(!gh.ready){
        if(ip_addr_isany(dns_getserver(0)))dns_setserver(0,&resolver);
        gh.pending=true;
        err_t err=dns_gethostbyname(gh.endpoint.host,&gh.ip,feed_dns,(void*)(uintptr_t)++gh.token);
        if(err==ERR_INPROGRESS)return;
        gh.pending=false;
        if(err){feed_end("DNS lookup failed");return;}
        gh.ready=true;
    }
    if(!direct_unicast(&gh.ip)){feed_end("Invalid source address");return;}
    if(!gh.endpoint.tls){
        if(!ip4_addr_netcmp(&gh.ip,netif_ip4_addr(netif_default),netif_ip4_netmask(netif_default)) ||
           ip_addr_cmp(&gh.ip,&game_ip)){
            feed_end("HTTP requires a local source");return;
        }
        if(!(gh.pcb=altcp_tcp_new_ip_type(IPADDR_TYPE_V4))){
            feed_end("No free TCP connection");return;
        }
        altcp_err(gh.pcb,feed_err);altcp_recv(gh.pcb,feed_rx);
        if(altcp_connect(gh.pcb,&gh.ip,gh.endpoint.port,feed_connect)!=ERR_OK)gh.failed=true;
        return;
    }
    if(compat_private(gh.ip.addr) || (ip4_addr1(&gh.ip)==169 && ip4_addr2(&gh.ip)==254) ||
       (ip4_addr1(&gh.ip)==100 && (ip4_addr2(&gh.ip)&192)==64)){
        feed_end("HTTPS requires a public host");return;
    }
    gh.tls=feed_tls_config();
    if(!gh.tls || !(gh.pcb=altcp_tls_new(gh.tls,IPADDR_TYPE_V4))){
        feed_end("TLS setup failed. Check memory and CA roots");return;
    }
    altcp_err(gh.pcb,feed_err);altcp_recv(gh.pcb,feed_rx);
    if(mbedtls_ssl_set_hostname(altcp_tls_context(gh.pcb),gh.endpoint.host) ||
       altcp_connect(gh.pcb,&gh.ip,gh.endpoint.port,feed_connect)!=ERR_OK)gh.failed=true;
}
// Stay inside the existing menu request window. No HTTP operation
// may continue writing to the package bank after a fallback or a new query.
static int sd_compatible(void){
#ifdef M2W_LOADER_BUS
    _Static_assert(sizeof sd_rules==sizeof patch_policy,"SD policy size");
    policy_patch=sd_rules_present;
    if(policy_patch)memcpy(&patch_policy,sd_rules,sizeof patch_policy);
    return disc_policy_ok();
#else
    return 1;
#endif
}
static int disc_sd_checked;
static int try_disc_sd(void){
    disc_sd_checked=1;
    if(sources.sd_disabled || !card_present)return 0;
    uint8_t *buf=banks[current^1];
    if(!sd_package(package_id,buf) || !package_shape(buf,little(buf+8)) || !sd_compatible())return 0;
    disc_label="sd";disc_provider="SD card";
    return 1;
}
static int package_lookup(int online,int first){
    if(first){
        if(gh.job)feed_end("Game launch");
        if(fetch.running)rule_finish(2000);
        disc_index=-1;disc_status=-1;disc_sd_checked=0;
    }
    if(disc_status==1)return 1;
    if(!online || sys_now()-updater.started>4450){
        if(gh.job>=DISC_PATCH)feed_end("Patch timeout");
        return !disc_sd_checked && try_disc_sd();
    }
    if(gh.job){
        if(gh.job<DISC_PATCH)return !disc_sd_checked && try_disc_sd();
        if(sys_now()-updater.started>=disc_deadline){
            feed_end("Source timeout");disc_status=-1;
        }
        else return -1;
    }
    if(disc_status==3){disc_status=0;feed_begin(DISC_PATCH,false);return -1;}
    disc_index=next_source(disc_index+1,0);
    if(!disc_sd_checked && (disc_index<0 || (unsigned)disc_index>=sd_position()) && try_disc_sd())return 1;
    if(disc_index<0)return 0;
    selected_source=disc_index;
    unsigned elapsed=sys_now()-updater.started,remaining=1;
    if(elapsed>=4450u)return !disc_sd_checked && try_disc_sd();
    for(unsigned j=disc_index+1;j<sources.count;j++)remaining+=sources.items[j].enabled;
    disc_deadline=elapsed+(4450u-elapsed)/remaining;
    int official=sources.items[disc_index].official;
    disc_status=0;feed_begin(official?DISC_INDEX:DISC_PATCH,false);
    return -1;
}
#endif
#endif
