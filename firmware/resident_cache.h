// RP2350 Pico 2 W. Two 36 KiB slots starting at flash offset 2 MiB.
// Only an empty or previously claimed slot is writable. Commit last.
#pragma once
#define CACHE_BASE 0x200000u
#define CACHE_SLOT (4096u+BUNDLE_SIZE)
#define CACHE_END (CACHE_BASE+2*CACHE_SLOT)
#ifndef CACHE_TEST
#include "hardware/flash.h"
#include "pico/flash.h"
extern uint8_t __flash_binary_end;
static atomic_bool cache_victim_ready;
static void cache_victim_init(void){
    cache_victim_ready=flash_safe_execute_core_init();
}
static int cache_fits(void){
    return PICO_FLASH_SIZE_BYTES>=CACHE_END &&
        (uintptr_t)&__flash_binary_end<=XIP_BASE+CACHE_BASE;
}
static const uint8_t *cache_at(unsigned off){
#ifdef M2W_OTA
    // A/B remaps runtime XIP addresses. The cache uses physical offsets.
    return (const uint8_t*)(XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE+off);
#else
    return (const uint8_t*)(XIP_BASE+off);
#endif
}
struct flash_part {unsigned off,n;const uint8_t *data;};
static void __not_in_flash_func(cache_write_part)(void *arg){
    struct flash_part *part=arg;
    if(part->data)flash_range_program(part->off,part->data,part->n);
    else flash_range_erase(part->off,part->n);
}
static int cache_write(unsigned off,const uint8_t *data,unsigned n){
    struct flash_part part={off,n,data};
    return cache_victim_ready && flash_safe_execute(cache_write_part,&part,100)==PICO_OK;
}
#endif
static const char cache_magic[16]="M2W-RES-CACHE01";
static int saved_slot=-1;
static int cache_valid(unsigned off){
    const uint8_t *p=cache_at(off);
    return !memcmp(p,cache_magic,16) && !memcmp(p+256,"DONE",4) &&
        authenticate(p+4096,p+16,p+24);
}
static void cache_restore(void){
    if(!cache_fits())return;
    for(unsigned i=0;i<2;i++){
        unsigned off=CACHE_BASE+i*CACHE_SLOT;
        if(!cache_valid(off))continue;
        const uint8_t *data=cache_at(off+4096);
        if(cached_bundle && little(data+8)<=little(banks[current]+8))continue;
        memcpy(banks[current],data,BUNDLE_SIZE);
        cached_bundle=1;saved_slot=i;
    }
}
static int cache_store(const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){
    if(!cache_fits())return 0;
    if(saved_slot>=0 && !memcmp(cache_at(CACHE_BASE+saved_slot*CACHE_SLOT+4096),
                                data,BUNDLE_SIZE))return 1;
    unsigned slot=saved_slot==0?1:0;
    unsigned off=CACHE_BASE+slot*CACHE_SLOT;
    const uint8_t *p=cache_at(off);
    if(memcmp(p,cache_magic,16)){
        for(unsigned i=0;i<CACHE_SLOT;i++)if(p[i]!=255)return 0;
    }
    uint8_t page[256]={0};
    memcpy(page,cache_magic,16);memcpy(page+16,nonce,8);memcpy(page+24,tag,32);
    if(!cache_write(off,NULL,4096) || !cache_write(off,page,sizeof page))return 0;
    for(unsigned i=0;i<BUNDLE_SIZE;i+=4096){
        if(!cache_write(off+4096+i,NULL,4096) || !cache_write(off+4096+i,data+i,4096))return 0;
    }
    if(memcmp(p+4096,data,BUNDLE_SIZE) || memcmp(p,page,sizeof page))return 0;
    memcpy(page,"DONE",4);
    if(!cache_write(off+256,page,sizeof page) || !cache_valid(off))return 0;
    saved_slot=slot;
    return 1;
}
