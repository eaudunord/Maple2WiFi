#pragma once
#include "sd_settings.h"
#include "mbedtls/md.h"
#ifndef SD_HOST_TEST
#include "hardware/sync.h"
// Reserved immediately after the two patch caches, outside both OTA slots.
// Provision once from a blank sector before core 1 and network interrupts start.
#define SD_KEY_AT CACHE_END
_Static_assert(SD_KEY_AT%4096==0 && SD_KEY_AT+4096<=PICO_FLASH_SIZE_BYTES,"SD key layout");
static void sd_random(uint8_t *p,unsigned n){
    while(n){
        uint64_t r=get_rand_64();
        unsigned take=n<8?n:8;
        memcpy(p,&r,take);p+=take;n-=take;
    }
}
static int sd_device_key(uint8_t key[32]){
    const uint8_t *page=cache_at(SD_KEY_AT);
    if(memcmp(page,"M2W-KEY1",8)){
        if(cache_victim_ready)return 0;
        for(int i=0;i<4096;i++)if(page[i]!=255)return 0;
        uint8_t buf[256]={0};
        memcpy(buf,"M2W-KEY1",8);sd_random(buf+8,32);
        for(int i=0;i<32;i++)buf[40+i]=~buf[8+i];
        uint32_t irq=save_and_disable_interrupts();
        flash_range_program(SD_KEY_AT,buf,sizeof buf);
        restore_interrupts(irq);
        int ok=!memcmp(page,buf,sizeof buf);
        mbedtls_platform_zeroize(buf,sizeof buf);
        if(!ok)return 0;
    }
    for(int i=0;i<32;i++)if((page[8+i]^page[40+i])!=255)return 0;
    memcpy(key,page+8,32);
    return 1;
}
static FATFS sd_fs;
static FIL sd_file;
static int sd_mount(void){
    card_limit=5000;card_start=sys_now();card_ready=0;
    return f_mount(&sd_fs,"0:",1)==FR_OK;
}
static void sd_unmount(void){f_mount(NULL,"0:",0);card_limit=1400;}
static int sd_read_file(const char *name,void *data,unsigned cap){
    UINT n=0;
    FRESULT rc=f_open(&sd_file,name,FA_READ);
    if(rc==FR_NO_FILE)return 0;
    if(rc!=FR_OK)return -1;
    int ok=f_size(&sd_file)>0 && f_size(&sd_file)<=cap &&
        f_read(&sd_file,data,f_size(&sd_file),&n)==FR_OK && n==f_size(&sd_file);
    return f_close(&sd_file)==FR_OK && ok?(int)n:-1;
}
static int sd_write_file(const char *name,const void *data,unsigned n,int existing){
    UINT wrote=0;
    if(f_open(&sd_file,name,FA_WRITE|(existing?FA_OPEN_EXISTING:FA_CREATE_ALWAYS))!=FR_OK)return 0;
    int ok=(!existing || f_size(&sd_file)==n) && f_write(&sd_file,data,n,&wrote)==FR_OK &&
        wrote==n && f_sync(&sd_file)==FR_OK;
    return f_close(&sd_file)==FR_OK && ok;
}
#endif
static const char *const sd_names[]={"0:/M2W/SAFE0.BIN","0:/M2W/SAFE1.BIN"};
#define SD_INI "0:/M2W/CONFIG.INI"
static char sd_text[2048];
static sd_settings settings;
static const char *sd_import(uint8_t key[32],const sd_settings *web,int len){
    if(!web)len=sd_read_file(SD_INI,sd_text,sizeof sd_text);
    if(len<=0)return "CHECK CONFIG.INI";
    if(!sd_device_key(key))return "KEY SECTOR BUSY";
    sd_vault v;
    unsigned best=0;
    int occupied=0,slot=0;
    memset(&settings,0,sizeof settings);
    for(int i=0;i<2;i++){
        int bytes=sd_read_file(sd_names[i],&v,sizeof v);
        if(bytes<0)return "VAULT READ ERROR";
        if(!bytes)continue;
        occupied=1;
        if(bytes!=sizeof v || memcmp(v.magic,"MSV1",4) || vault_number(&v)<=best)continue;
        sd_secrets temp;
        if(vault_crypt(0,&v,&temp,key)){
            best=vault_number(&v);slot=i^1;settings.secret=temp;
        }
        mbedtls_platform_zeroize(&temp,sizeof temp);
    }
    if(occupied && !best)return "VAULT KEY ERROR";
    sd_secrets prior=settings.secret;
    if(web)settings.secret=web->secret;
    int dirty=0;
    int ok=sd_parse(sd_text,len,&settings,&dirty);
    int change=memcmp(&prior,&settings.secret,sizeof prior);
    mbedtls_platform_zeroize(&prior,sizeof prior);
    if(!ok || (web && dirty))return "INVALID CONFIG.INI";
    if(change){
        if(!++best)return "VAULT FULL";
        memcpy(v.magic,"MSV1",4);memcpy(v.generation,&best,4);
        sd_random(v.nonce,12);
        if(!vault_crypt(1,&v,&settings.secret,key) ||
           !sd_write_file(sd_names[slot],&v,sizeof v,0))return "VAULT WRITE ERROR";
        sd_vault check;
        if(sd_read_file(sd_names[slot],&check,sizeof check)!=sizeof check ||
           memcmp(&v,&check,sizeof v))return "VAULT VERIFY ERROR";
    }
    if(dirty){
        if(!sd_write_file(SD_INI,sd_text,len,1))return "INI NOT MASKED";
        static char verify[sizeof sd_text];
        ok=sd_read_file(SD_INI,verify,sizeof verify)==len && !memcmp(sd_text,verify,len);
        mbedtls_platform_zeroize(verify,sizeof verify);
        if(!ok)return "CHECK INI MASK";
    }
    return NULL;
}
static const char *sd_load(void){
    uint8_t key[32];
    const char *err=sd_mount()?sd_import(key,NULL,0):"CHECK FAT32 CARD";
    sd_unmount();
    mbedtls_platform_zeroize(key,sizeof key);
    mbedtls_platform_zeroize(sd_text,sizeof sd_text);
    if(err)mbedtls_platform_zeroize(&settings,sizeof settings);
    return err;
}

#ifndef SD_HOST_TEST
#include "service_store.h"
#endif
#if defined(M2W_VPN) && !defined(SD_HOST_TEST)
static int sd_parse_vpn(unsigned index,ovpn_conf_t *conf){
    char name[32];
    snprintf(name,sizeof name,"0:/M2W/VPN%u.BIN",index);
    uint8_t *buf=malloc(24576+29);
    if(!buf)return -1;
    int n;
    if(service_addr)n=service_vpn(index,buf);
    else{
        n=sd_mount()?sd_read_file(name,buf,12288+28):0;
        sd_unmount();
    }
    int rc=-1;
    if(n>28){
        uint8_t key[32];
        mbedtls_gcm_context ctx;
        mbedtls_gcm_init(&ctx);
        const unsigned char domain[]="M2W VPN profiles v1";
        if(!mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),update_key,32,
                           domain,sizeof domain-1,key) &&
           !mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256) &&
           !mbedtls_gcm_auth_decrypt(&ctx,n-28,buf,12,(uint8_t*)name,strlen(name),
                                     buf+n-16,16,buf+12,buf+12316)){
            buf[12316+n-28]=0;
            rc=ovpn_conf_parse((char*)buf+12316,conf);
        }
        mbedtls_gcm_free(&ctx);
        mbedtls_platform_zeroize(key,sizeof key);
    }
    mbedtls_platform_zeroize(buf,24576+29);free(buf);
    return rc;
}
#endif
