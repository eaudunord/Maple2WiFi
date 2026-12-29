#pragma once
#include "sd_settings.h"
// Network identity is per slot. Pairing, VPN and service permissions stay device-wide.
typedef struct {
    char ssid[33],pass[65];
    uint8_t lan,ip[4],mask[4],gw[4],dns[4],used;
} net_profile;
typedef struct {net_profile slots[4];uint8_t selected;} profile_set;
static profile_set networks;
static int profile_card;
static void profile_capture(net_profile *p,const sd_settings *c){
    memcpy(p->ssid,c->secret.ssid,33);memcpy(p->pass,c->secret.pass,65);
    // Preserve the encrypted profile record size. Bit 6 opts out of GameSpy compatibility. Older records default to enabled.
    p->lan=c->lan|(c->bba_force?128:0)|(c->gamespy_off?64:0);p->used=1;
    memcpy(p->ip,c->ip,4);memcpy(p->mask,c->mask,4);
    memcpy(p->gw,c->gw,4);memcpy(p->dns,c->dns,4);
}
static void profile_apply(sd_settings *c,const net_profile *p){
    memcpy(c->secret.ssid,p->ssid,33);memcpy(c->secret.pass,p->pass,65);
    c->lan=p->lan&63;c->gamespy_off=(p->lan>>6)&1;c->bba_force=p->lan>>7;
    memcpy(c->ip,p->ip,4);memcpy(c->mask,p->mask,4);
    memcpy(c->gw,p->gw,4);memcpy(c->dns,p->dns,4);
}
typedef struct {
    uint8_t magic[8];
    uint32_t generation;
    uint8_t iv[12],data[sizeof(profile_set)],tag[16];
} net_record;
_Static_assert(sizeof(net_record)<768,"profile record");
static int profile_cipher(net_record *r,profile_set *set,const uint8_t key[32],int seal){
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    if(!rc && seal)rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof *set,
        r->iv,12,(uint8_t*)r,12,(uint8_t*)set,r->data,16,r->tag);
    else if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,sizeof *set,r->iv,12,(uint8_t*)r,12,
        r->tag,16,r->data,(uint8_t*)set);
    mbedtls_gcm_free(&ctx);
    return !rc;
}
typedef struct {uint32_t since,tap,opened;int down,fired,first,prompt;} setup_hold;
// A short release is ignored. A long press consumes its eventual release.
static int setup_gesture(setup_hold *h,uint32_t now,int down,int locked){
    if(locked){*h=(setup_hold){0};return 0;}
    if(down && !h->down){h->since=now;h->fired=0;}
    uint32_t dt=now-h->since;
    int event=!h->fired && h->down?(dt>=10000?10:(!down && dt>=3000?3:0)):0;
    if(event)h->fired=1;
    h->down=down;
    return event;
}

// A prompt consumes its own press, including the release after confirmation.
enum { BUTTON_CANCEL=1, BUTTON_DCNET=2 };
static int front_event(setup_hold *h,uint32_t now,int down,int serving){
    int release=h->down && !down && !h->fired;
    uint32_t duration=now-h->since;
    int event=setup_gesture(h,now,down,0);
    if(serving){
        h->first=h->prompt=0;
        return event==10?10:release?BUTTON_CANCEL:0;
    }
    if(h->prompt){
        // Five seconds to begin the hold. A timely press gets the full
        // three seconds, even when its release is the threshold sample.
        int timely=(down || release) && h->since-h->opened<5000;
        if((!timely && now-h->opened>=5000) || release || (down && now-h->since>=3000)){
            int confirm=timely && now-h->since>=3000;
            h->prompt=0;h->fired=1;
            return confirm?BUTTON_DCNET:0;
        }
        return 0;
    }
    // Measure the gap between taps without charging the second press
    // against it. A longer press is still reserved for setup.
    if(h->first && ((down || release)?h->since:now)-h->tap>600)h->first=0;
    if(release && duration>=25 && duration<=450){
        if(h->first){h->first=0;h->prompt=1;h->opened=now;}
        else{h->first=1;h->tap=now;}
    }
    return event;
}

#if !defined(SD_HOST_TEST) || defined(PROFILE_HOST_TEST)
#define NET_BASE (SD_KEY_AT+4096u)
_Static_assert(NET_BASE+8192<=PICO_FLASH_SIZE_BYTES,"profile flash bounds");
static const char *const net_paths[]={"0:/M2W/NET0.BIN","0:/M2W/NET1.BIN"};
static unsigned net_generation,net_target;
static int profile_unused(unsigned index){
    const uint8_t *p=cache_at(NET_BASE+4096*index);
    for(unsigned i=0;i<4096;i++)if(p[i]!=255)return 0;
    return 1;
}
// Scan the selected medium only. Never erase an unrelated flash sector.
static int profile_read(const uint8_t key[32]){
    net_record r;
    int present=0;
    for(unsigned i=0;i<2;i++){
        if(profile_card){
            int n=sd_read_file(net_paths[i],&r,sizeof r);
            if(!n)continue;
            present=1;
            if(n!=sizeof r)continue;
        }else{
            if(profile_unused(i))continue;
            present=1;
            memcpy(&r,cache_at(NET_BASE+4096*i),sizeof r);
        }
        if(memcmp(r.magic,"M2W-NET1",8) || r.generation<=net_generation)continue;
        profile_set tmp;
        if(profile_cipher(&r,&tmp,key,0) && tmp.selected<4 && tmp.slots[tmp.selected].used){
            networks=tmp;net_generation=r.generation;net_target=i^1;
        }
        mbedtls_platform_zeroize(&tmp,sizeof tmp);
    }
    return net_generation?1:present?-1:0;
}
static int profile_write(const uint8_t key[32]){
    // The inactive slot becomes current only after its authentication tag verifies.
    union {net_record r;uint8_t bytes[768];} buf={0};
    net_record *r=&buf.r;
    memcpy(r->magic,"M2W-NET1",8);
    r->generation=net_generation+1;
    sd_random(r->iv,12);
    if(!r->generation || !profile_cipher(r,&networks,key,1))return 0;
    if(profile_card){
        net_record check;
        return sd_write_file(net_paths[net_target],r,sizeof *r,0) &&
            sd_read_file(net_paths[net_target],&check,sizeof check)==sizeof check &&
            !memcmp(r,&check,sizeof check);
    }
    unsigned off=NET_BASE+net_target*4096;
    if(!profile_unused(net_target)){
        if(memcmp(cache_at(off),"M2W-NET1",8) || !cache_write(off,NULL,4096))return 0;
    }
    return cache_write(off,buf.bytes,768) && !memcmp(cache_at(off),r,sizeof *r);
}
#endif
