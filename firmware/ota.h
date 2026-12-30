// Pico 2 W paired A/B updater. Flash offsets are physical, never runtime XIP.
#pragma once
#ifndef M2W_SD_CONFIG
#ifndef patch_host
#define patch_host dbg.host
#endif
#endif
#ifndef OTA_TEST
#include "pico/bootrom.h"
#include "boot/picoboot.h"
#include "boot/picobin.h"
#include "hardware/structs/watchdog.h"
#endif
#include "mbedtls/gcm.h"
#include "mbedtls/md.h"
#include "mbedtls/sha256.h"

#ifdef M2W_DUAL_BOOT
#define OTA_LIMIT (732u*1024u)
#define OTA_SECOND 0x280000u
#define OTA_MODE "M2W-DUAL1-01"
#else
#define OTA_LIMIT (1016u*1024u)
#define OTA_SECOND 1048576u
#define OTA_MODE "M2W-SDCFG-01"
#endif
#define OTA_CHECK 0xffffffffu
#define OTA_READY 0xfffffffeu
#define OTA_IMAGE 0x138u
static const volatile char ota_layout[]="M2W-OTA-01";
static const unsigned ota_base[2]={8192,OTA_SECOND};
_Static_assert(CACHE_BASE>=1048576+OTA_LIMIT && PICO_FLASH_SIZE_BYTES>=CACHE_END,"OTA layout");
static struct {
    struct udp_pcb *pcb;
    mbedtls_gcm_context gcm;
    uint32_t dest,version,index,size,sent,start,received,check_at;
    int enabled,trial,waiting,progress;
    uint32_t trial_start,trial_feed,report_at;
    uint8_t auth[32],query[92],wire[1056],plain[1024];
    _Alignas(4) uint8_t header[4096],sector[4096];
} ota;

#ifdef M2W_FEEDS
// 1 checks only, 2 holds a verified offer, 3 permits this digest once.
static unsigned local_probe;
static uint8_t local_hash[32];
#endif
static int ota_mac(const uint8_t *key,const uint8_t *buf,size_t n,uint8_t *out){
    return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),key,32,buf,n,out)==0;
}

static int ota_keys(void){
    // Both ends must have exactly the same pairing and settings.
    uint8_t context[147]="MFW1 request",key[32];
#ifdef M2W_SD_CONFIG
    static const volatile char mode[]=OTA_MODE;
    for(unsigned i=0;i<sizeof mode;i++)context[12+i]=mode[i];
#else
    memcpy(context+12,(const void*)config.ssid,114);
    memcpy(context+126,(const void*)&lan_config.settings,13);
    memcpy(context+139,(const void*)afo_config.ip,4);
    memcpy(context+143,(const void*)dbg_cfg.host,4);
#endif
    if(!ota_mac(update_key,context,sizeof context,ota.auth))return 0;
    memcpy(context,"MFW1 content",12);
    if(!ota_mac(update_key,context,sizeof context,key))return 0;
    mbedtls_gcm_init(&ota.gcm);
    return !mbedtls_gcm_setkey(&ota.gcm,MBEDTLS_CIPHER_ID_AES,key,256);
}

static int ota_layout_ok(boot_info_t *info){
    uint32_t pt[5];
    if(!rom_get_boot_info(info) || (unsigned)info->partition>1 ||
       rom_get_partition_table_info(pt,5,PT_INFO_PARTITION_LOCATION_AND_FLAGS)!=5 ||
       pt[0]!=PT_INFO_PARTITION_LOCATION_AND_FLAGS)return 0;
    for(unsigned i=0;i<2;i++){
        unsigned loc=pt[1+2*i];
        if((loc&0x1fff)!=ota_base[i]/4096 ||
           ((loc>>13)&0x1fff)!=(ota_base[i]+OTA_LIMIT)/4096-1)return 0;
    }
    return rom_flash_runtime_to_storage_addr(XIP_BASE)==XIP_BASE+ota_base[info->partition] &&
       (uintptr_t)&__flash_binary_end<=XIP_BASE+OTA_LIMIT && ota_layout[0]=='M';
}

// RP2350 ROM starts a ~16.8 s timer before application startup. Preserve
// its rollback target and control bits. Only extend while the loop runs.
static void ota_trial_tick(uint32_t now){
    uint32_t elapsed=now-ota.trial_start;
    if(elapsed>=45000u || now-ota.trial_feed<4000u)return;
    watchdog_hw->load=WATCHDOG_LOAD_BITS;
    ota.trial_feed=now;
}

static int ota_setup(void){
    boot_info_t boot;
    if(!ota_layout_ok(&boot) || !ota_keys())return 0;
    ota.dest=ota_base[1-boot.partition];
    ota.version=little((const uint8_t*)(XIP_BASE+OTA_IMAGE+12));
    ota.trial=!!(boot.tbyb_and_update_info&BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING);
    if(ota.trial){
        ota.trial_start=sys_now();
        ota.trial_feed=ota.trial_start-4000u;
        ota_trial_tick(ota.trial_start);
        panel_message("UPDATE TRIAL","WAITING FOR LAN");
    }
    ota.check_at=sys_now()+8000;
    return 1;
}

static void ota_rx(void *arg,struct udp_pcb *pcb,struct pbuf *p,const ip_addr_t *addr,u16_t port){
    // Network callbacks only copy. Never erase/program inside lwIP.
    if(ota.waiting && !ota.received && port==DBG_PORT && ip_addr_cmp(addr,&patch_host) &&
       p->tot_len>=32 && p->tot_len<=sizeof ota.wire && !pbuf_memcmp(p,0,"MFR1",4))
        ota.received=pbuf_copy_partial(p,ota.wire,p->tot_len,0);
    pbuf_free(p);
}

static void ota_stop(const char *why){
    if(ota.size){
        panel_message("UPDATE STOPPED",why);
        dbg_event("OTA_STOP",&patch_host,0,0,0,ota.index,-1);
    }
#ifdef M2W_FEEDS
    if(local_probe==1 || local_probe==3)local_probe=0;
#endif
    ota.size=ota.received=ota.waiting=0;
    ota.check_at=sys_now()+10000;
}

static void ota_ask(unsigned index){
    ota.index=index;
    memcpy(ota.query+24,&index,4);
    if(!ota_mac(ota.auth,ota.query,60,ota.query+60)){ota_stop("AUTH ERROR");return;}
    ota.sent=sys_now()-350;
    ota.waiting=1;
}

static int ota_store(unsigned off,const uint8_t *page){
    if(off%4096 || off>OTA_LIMIT-4096 || !cache_victim_ready)return 0;
    unsigned addr=ota.dest+off;
    return cache_write(addr,NULL,4096) && cache_write(addr,page,4096) &&
           !memcmp(cache_at(addr),page,4096);
}

static int ota_verify(void){
    // Sector zero stays erased while downloading. No partial executable
    // can be selected by the ROM. Hash the body back from physical flash.
    const uint8_t *m=ota.header+OTA_IMAGE;
    if(little(m)!=0xffffded3 || little(m+4)!=0x90210142 || little(m+8)!=0x248 ||
       little(m+12)!=ota.version+1)return 0;
    uint8_t digest[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0) &&
        !mbedtls_sha256_update(&ctx,ota.header,4096) &&
        !mbedtls_sha256_update(&ctx,cache_at(ota.dest+4096),ota.size-4096) &&
        !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,ota.query+28,32);
    mbedtls_sha256_free(&ctx);
    return ok;
}

static int ota_busy(void){
    return active || desired || update_state!=IDLE || updater.running ||
           (uint32_t)(time_us_32()-ota_maple_us)<5000000u;
}

static void ota_accept(unsigned n){
    unsigned i=ota.index;
    if(i==OTA_CHECK){
        if(n!=36)return;
        unsigned size=little(ota.plain);
        if(size<=4096 || size>OTA_LIMIT || size%256)return;
#ifdef M2W_FEEDS
        if(local_probe==1){
            memcpy(local_hash,ota.plain+4,32);
            local_probe=2;ota.waiting=0;return;
        }
        if(local_probe==3 && memcmp(local_hash,ota.plain+4,32)){ota_stop("OFFER CHANGED");return;}
#endif
        ota.size=size;ota.progress=-1;ota.start=sys_now();
        memcpy(ota.query+28,ota.plain+4,32);
        panel_message("FIRMWARE UPDATE","PREPARING SLOT");
        dbg_event("OTA_START",&patch_host,0,0,0,size,0);
        if(!cache_write(ota.dest,NULL,4096)){ota_stop("ERASE ERROR");return;}
        ota_ask(0);
        return;
    }
    if(i==OTA_READY){
        if(n!=32 || memcmp(ota.plain,ota.query+28,32))return;
        if(ota_busy()){ota_stop("MAPLE BUSY");return;}
        panel_message("UPDATE VERIFIED","TRIAL REBOOT");
        if(ota_busy() || !ota_store(0,ota.header)){ota_stop("HEADER ERROR");return;}
        if(ota_busy()){ota_stop("MAPLE BUSY");return;}
        if(rom_reboot(REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE,100,XIP_BASE+ota.dest,0)){
            ota_stop("REBOOT FAILED");return;
        }
        for(;;)tight_loop_contents();
    }
    unsigned pos=i*1024,remain=ota.size-pos;
    if(n!=(remain<1024?remain:1024))return;
    uint8_t *page=pos<4096?ota.header:ota.sector;
    if(!(pos%4096))memset(page,0xff,4096);
    memcpy(page+pos%4096,ota.plain,n);
    if(pos>=4096 && (n==remain || i%4==3) && !ota_store(pos&~4095u,page)){
        ota_stop("FLASH ERROR");return;
    }
    int progress=(pos+n)*20/ota.size;
    if(progress!=ota.progress){
        char msg[22];
        snprintf(msg,sizeof msg,"WRITING %d%%",progress*5);
        panel_message("FIRMWARE UPDATE",msg);
        ota.progress=progress;
    }
    if(n<remain){ota_ask(i+1);return;}
    panel_message("FIRMWARE UPDATE","VERIFYING");
    if(!ota_verify()){ota_stop("IMAGE INVALID");return;}
    ota_ask(OTA_READY);
}

static void ota_poll(struct netif *sta,int wifi){
    if(!ota.enabled)return;
    if(ota.trial){
        // Leave the boot ROM watchdog armed until the network and Maple core start.
        if(!wifi || !cache_victim_ready){
            ota_trial_tick(sys_now());
            return;
        }
#ifdef M2W_PAIR
        if(!trial_loader_ready()){
            ota.enabled=0;panel_message("LOADER FAILED","WAIT FOR ROLLBACK");return;
        }
#endif
        if(rom_explicit_buy(ota.header,sizeof ota.header)){
            ota.enabled=0;panel_message("TRIAL FAILED","WAIT FOR ROLLBACK");return;
        }
        ota.trial=0;
        ota.report_at=sys_now()+6000;
        dbg_event("OTA_CONFIRMED",&patch_host,0,0,0,ota.version,0);
        panel_message("UPDATE ACCEPTED","NETWORK READY");
        ota.check_at=sys_now()+10000;
        return;
    }
    unsigned now=sys_now();
    // The first debug datagram can be lost during address resolution.
    if(ota.report_at && wifi && (int32_t)(now-ota.report_at)>=0){
        ota.report_at=0;
        dbg_event("OTA_RUNNING",&patch_host,0,0,0,ota.version,0);
    }
#ifdef M2W_SD_CONFIG
#ifdef M2W_FEEDS
    if(local_probe==2 || (!ota_allowed && !local_probe))return;
#else
    if(!ota_allowed)return;
#endif
#endif
    if(!wifi || ota_busy() || !cache_victim_ready || ip_addr_isany(&patch_host) ||
       !ip4_addr_net_eq(&patch_host,netif_ip4_addr(sta),netif_ip4_netmask(sta)) ||
       ip4_addr_isbroadcast(&patch_host,sta) || ip_addr_cmp(&patch_host,netif_ip4_addr(sta))){
        if(ota.waiting)ota_stop("LINK OR MAPLE BUSY");
        return;
    }
    if(!ota.waiting){
        if((int32_t)(now-ota.check_at)<0)return;
        if(!ota.pcb){
            ota.pcb=udp_new();
            if(!ota.pcb)return;
            udp_bind_netif(ota.pcb,sta);ota.pcb->ttl=1;
            udp_recv(ota.pcb,ota_rx,NULL);
        }
        uint64_t nonce[2]={get_rand_64(),get_rand_64()};
        memset(ota.query,0,sizeof ota.query);
        memcpy(ota.query,"MFW1",4);memcpy(ota.query+4,nonce,16);
        memcpy(ota.query+20,&ota.version,4);
        ota.start=now;
        ota_ask(OTA_CHECK);
    }
    if(now-ota.start>(ota.size?180000u:1500u)){ota_stop("SERVER TIMEOUT");return;}
    if(ota.received){
        unsigned n=ota.received-32;ota.received=0;
        if(!mbedtls_gcm_auth_decrypt(&ota.gcm,n,ota.wire+4,12,ota.query,60,
                 ota.wire+16+n,16,ota.wire+16,ota.plain)){
            ota_accept(n);return;
        }
    }
    if(now-ota.sent<350)return;
    ota.sent=now;
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,sizeof ota.query,PBUF_RAM);
    if(p){
        pbuf_take(p,ota.query,sizeof ota.query);
        udp_sendto_if(ota.pcb,p,&patch_host,DBG_PORT,sta);
        pbuf_free(p);
    }
}
