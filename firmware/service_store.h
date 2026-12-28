// Service configuration is independent of network slots. Two 100 KiB banks
// store an encrypted descriptor and the same sealed VPN objects used on SD.
#pragma once
#include "mbedtls/sha256.h"
#define SERVICE_LIMIT (8u*12316u)
typedef struct {
    uint8_t format[8],debug,patch,ota,count,debug_ip[4],patch_ip[4],pair[32],afo[4];
    uint32_t lengths[8];
} service_config;
_Static_assert(sizeof(service_config)==88,"PC service layout");
typedef struct {service_config config;uint8_t digest[32];dc_settings presence;} service_manifest;
typedef struct {
    uint8_t magic[8];uint32_t generation;
    uint8_t iv[12],tag[16],cipher[sizeof(service_manifest)];
} service_header;
_Static_assert(sizeof(service_header)<=256 && 512+SERVICE_LIMIT<=SERVICE_SLOT,"service bank layout");
static unsigned service_addr,service_generation;
static uint32_t service_lengths[8];
static int service_valid(const service_config *c,unsigned *total){
    static const uint8_t zero[32]={0};
    if(memcmp(c->format,"M2WSVC01",8) || c->debug>1 || c->patch>1 || c->ota>c->patch ||
       c->count>8 || (c->patch && !sd_unicast(c->patch_ip)) ||
       (c->debug && !sd_unicast(c->debug_ip)) || !sd_unicast(c->afo) ||
       ((c->patch || c->count) && !memcmp(c->pair,zero,32)))return 0;
    *total=0;
    for(unsigned i=0;i<8;i++){
        unsigned n=c->lengths[i];
        if(i<c->count?(n<=28 || n>12316):n!=0)return 0;
        *total+=n;
    }
    return 1;
}
static int service_crypt(service_header *h,service_manifest *m,const uint8_t key[32],int seal){
    // Version 1 ended immediately after the digest. Authenticate exactly
    // the original bytes and default the new opt-in fields to zero.
    unsigned size=!memcmp(h->magic,"M2W-SV01",8)?120:sizeof *m;
    if(!seal)memset(m,0,sizeof *m);
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    if(!rc && seal)rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,size,h->iv,12,
        (uint8_t*)h,12,(uint8_t*)m,h->cipher,16,h->tag);
    else if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,size,h->iv,12,(uint8_t*)h,12,
        h->tag,16,h->cipher,(uint8_t*)m);
    mbedtls_gcm_free(&ctx);
    return !rc;
}
static int service_check(unsigned off,const uint8_t key[32],service_manifest *m){
    service_header h;
    memcpy(&h,cache_at(off+256),sizeof h);
    unsigned bytes;
    uint8_t hash[32];
    return (!memcmp(h.magic,"M2W-SV01",8) || !memcmp(h.magic,"M2W-SV02",8)) &&
        h.generation && service_crypt(&h,m,key,0) && dc_valid(&m->presence) &&
        service_valid(&m->config,&bytes) && !mbedtls_sha256(cache_at(off+512),bytes,hash,0) &&
        !memcmp(hash,m->digest,32);
}
static void service_load(sd_settings *cfg,const uint8_t key[32]){
    service_generation=service_addr=0;
    for(unsigned i=0;i<2;i++){
        unsigned off=SERVICE_BASE+i*SERVICE_SLOT;
        service_manifest m;
        if(service_check(off,key,&m) && little(cache_at(off+264))>service_generation){
            service_addr=off;service_generation=little(cache_at(off+264));
            service_config *c=&m.config;
            cfg->presence=m.presence;
            memcpy(cfg->secret.pairing,c->pair,32);
            memcpy(cfg->patch_ip,c->patch_ip,4);memcpy(cfg->debug_ip,c->debug_ip,4);
            memcpy(cfg->afo,c->afo,4);memcpy(service_lengths,c->lengths,sizeof service_lengths);
            cfg->profiles=c->count;cfg->debug=c->debug;cfg->patch=c->patch;cfg->ota=c->ota;
        }
        mbedtls_platform_zeroize(&m,sizeof m);
    }
}
static int service_vpn(unsigned i,uint8_t *buf){
    if(!service_addr || i>=8 || !service_lengths[i])return 0;
    unsigned off=service_addr+512;
    for(unsigned j=0;j<i;j++)off+=service_lengths[j];
    memcpy(buf,cache_at(off),service_lengths[i]);
    return service_lengths[i];
}
static int service_empty(unsigned off){
    const uint8_t *p=cache_at(off);
    for(unsigned i=0;i<SERVICE_SLOT;i++)if(p[i]!=255)return 0;
    return 1;
}
static int service_program(const uint8_t key[32],service_manifest *m,const uint8_t *data,unsigned len){
    unsigned off=service_addr==SERVICE_BASE?SERVICE_BASE+SERVICE_SLOT:SERVICE_BASE;
    union {service_header h;uint8_t raw[256];} page={0};
    service_header *h=&page.h;
    const dc_settings blank_presence={0};
    memcpy(h->magic,memcmp(&m->presence,&blank_presence,sizeof blank_presence)?"M2W-SV02":"M2W-SV01",8);h->generation=service_generation+1;
    sd_random(h->iv,12);
    if(!h->generation || !service_crypt(h,m,key,1))return 0;
    int blank=service_empty(off);
    if(!blank && memcmp(cache_at(off),"M2W-BNK1",8))return 0;
    // A marker reserves this bank. Commit the descriptor last.
    uint8_t tmp[256]={0};
    memcpy(tmp,"M2W-BNK1",8);
    if((!blank && !cache_write(off,NULL,4096)) || !cache_write(off,tmp,256))return 0;
    for(unsigned pos=0;pos<len;){
        unsigned dest=off+512+pos,n=4096-(dest%4096);
        if(n>len-pos)n=len-pos;
        if(!blank && !(dest%4096) && !cache_write(dest,NULL,4096))return 0;
        unsigned full=n&~255u;
        // The web editor can copy the previous VPN bank. Stage each page
        // in SRAM before flash programming temporarily disables XIP.
        for(unsigned j=0;j<full;j+=256){
            memcpy(tmp,data+pos+j,256);
            if(!cache_write(dest+j,tmp,256))return 0;
        }
        if(n>full){
            memset(tmp,0,256);memcpy(tmp,data+pos+full,n-full);
            if(!cache_write(dest+full,tmp,256))return 0;
        }
        pos+=n;
    }
    if(memcmp(cache_at(off+512),data,len) || !cache_write(off+256,page.raw,256))return 0;
    return service_check(off,key,m);
}
static int service_save_with_presence(const dc_settings *presence,const service_config *c,const uint8_t *data,unsigned len,const uint8_t key[32]){
    unsigned expected;
    if(!service_valid(c,&expected) || expected!=len)return 0;
    service_manifest m={0},old={0};
    m.config=*c;
    int ok=!mbedtls_sha256(data,len,m.digest,0);
    int have=service_addr && service_check(service_addr,key,&old);
    if(presence)m.presence=*presence;
    else if(have)m.presence=old.presence;
    if(ok && !(have && !memcmp(&m,&old,sizeof m)))
        ok=service_program(key,&m,data,len);
    mbedtls_platform_zeroize(&m,sizeof m);mbedtls_platform_zeroize(&old,sizeof old);
    return ok;
}

static int service_save(const service_config *c,const uint8_t *data,unsigned len,const uint8_t key[32]){
    return service_save_with_presence(NULL,c,data,len,key);
}

// Service flags are device-wide. Retain the authenticated sealed VPN objects.
static int service_edit(const sd_settings *s,const uint8_t key[32]){
    service_config c={.format="M2WSVC01",.debug=s->debug,.patch=s->patch,.ota=s->ota,.count=s->profiles};
    memcpy(c.debug_ip,s->debug_ip,4);memcpy(c.patch_ip,s->patch_ip,4);
    memcpy(c.pair,s->secret.pairing,32);memcpy(c.afo,s->afo,4);
    unsigned len=0;
    if(s->profiles){
        service_manifest m;
        if(!service_addr || !service_check(service_addr,key,&m) ||
           m.config.count!=s->profiles || memcmp(c.pair,m.config.pair,32))return 0;
        memcpy(c.lengths,m.config.lengths,sizeof c.lengths);
        mbedtls_platform_zeroize(&m,sizeof m);
    }
    int ok=service_valid(&c,&len) && service_save_with_presence(&s->presence,&c,len?cache_at(service_addr+512):c.format,len,key);
    mbedtls_platform_zeroize(&c,sizeof c);
    return ok;
}
