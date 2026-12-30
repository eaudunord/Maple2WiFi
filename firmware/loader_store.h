#pragma once
#include "loader_wire.h"
// Each sector has one ownership page and twenty Maple pages. The signed
// descriptor in sector zero commits the whole set. Other sectors use its hash.
typedef struct {
    uint8_t magic[8];
    uint32_t index;
    loader_manifest h;
    uint8_t reserved[52];
} loader_sector;
_Static_assert(sizeof(loader_sector)==256 && LD_SECTOR_DATA+256==4096,"loader layout");
_Static_assert(PACKAGE_SECTORS>=LD_FLASH_PAGES+11,"retain package and redirect space");
static loader_manifest ld_active,ld_offer;
static uint8_t ld_slots[LD_FLASH_PAGES],ld_dest[LD_FLASH_PAGES];
static unsigned ld_count,ld_seen;
static atomic_bool ld_available;
static const loader_sector *ld_at(unsigned i){
    return (const loader_sector*)cache_at(package_off(i));
}
static int ld_owned(unsigned i){
    return !memcmp(ld_at(i)->magic,"M2W-LD01",8);
}
static int ld_signed(const loader_manifest *h){
    uint8_t hash[32];
    return loader_shape(h) && !mbedtls_sha256((const uint8_t*)h,128,hash,0) &&
        device_signature(hash,h->signature);
}
static unsigned ld_blocks(unsigned n){
    return (n+LD_SECTOR_DATA-1)/LD_SECTOR_DATA;
}
static int ld_check(const loader_manifest *h,const uint8_t *map){
    mbedtls_sha256_context ctx;
    uint8_t digest[32];
    mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0);
    for(unsigned i=0,n=h->packed;ok && n;i++){
        unsigned take=n>LD_SECTOR_DATA?LD_SECTOR_DATA:n;
        const loader_sector *s=ld_at(map[i]);
        ok=ld_owned(map[i]) && s->index==i && !memcmp(&s->h,h,sizeof *h) &&
            !mbedtls_sha256_update(&ctx,(const uint8_t*)(s+1),take);
        n-=take;
    }
    ok=ok && !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,h->packed_sha,32);
    mbedtls_sha256_free(&ctx);
    return ok;
}
static void ld_restore(void){
    ld_available=false;
    memset(&ld_active,0,sizeof ld_active);
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        if(!ld_owned(i))continue;
        const loader_sector *s=ld_at(i);
        if(!s->index && s->h.generation>ld_active.generation && ld_signed(&s->h))
            ld_active=s->h;
    }
    if(!ld_active.generation)return;
    memset(ld_slots,255,sizeof ld_slots);
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        const loader_sector *s=ld_at(i);
        if(ld_owned(i) && s->index<LD_FLASH_PAGES && !memcmp(&s->h,&ld_active,sizeof ld_active))
            ld_slots[s->index]=i;
    }
    for(unsigned i=0;i<ld_blocks(ld_active.packed);i++)if(ld_slots[i]==255)return;
    ld_available=ld_active.min_fw<=M2W_FEED_RELEASE && ld_check(&ld_active,ld_slots);
}
static int ld_allowed(const loader_manifest *h){
    if(!ld_signed(h))return 0;
    if(h->generation==ld_active.generation)return !memcmp(h,&ld_active,128);
    return h->generation>ld_active.generation &&
        (h->release>=ld_active.release || h->rollback) &&
        (h->release!=ld_active.release || !memcmp(h->image_sha,ld_active.image_sha,32));
}
static int ld_prepare(void){
    if(!ld_allowed(&ld_offer) || ld_offer.min_fw>M2W_FEED_RELEASE)return 0;
    ld_count=ld_blocks(ld_offer.packed);ld_seen=0;
    // Use only empty sectors, loader-owned records or disposable paired cache
    // records. Reserve the old commit sector until the final write.
    unsigned count=0,commit=PACKAGE_SECTORS;
    for(unsigned i=0;i<PACKAGE_SECTORS;i++)
        if(ld_owned(i) && !ld_at(i)->index && ld_at(i)->h.generation==ld_active.generation)
            commit=i;
    if(commit<PACKAGE_SECTORS)ld_dest[count++]=commit;
    for(unsigned pass=0;pass<3;pass++){
        for(unsigned i=0;i<PACKAGE_SECTORS && count<ld_count;i++){
            if(i==commit)continue;
            if(pass==0?ld_owned(i):pass==1?package_blank(i):package_header(package_at(i)))
                ld_dest[count++]=i;
        }
    }
    return count==ld_count;
}
static int ld_write(unsigned i,const uint8_t *data){
    unsigned off=package_off(ld_dest[i]);
    loader_sector s={.magic="M2W-LD01",.index=i,.h=ld_offer};
    ld_available=false;
    // Claim first so an interrupted sector can be reused. A record is never
    // served until its entire signed digest has been read back on boot.
    return cache_write(off,NULL,4096) && cache_write(off,(const uint8_t*)&s,sizeof s) &&
        !memcmp(cache_at(off),&s,sizeof s) && cache_write(off+256,data,LD_SECTOR_DATA) &&
        !memcmp(cache_at(off+256),data,LD_SECTOR_DATA);
}
static int ld_append(const uint8_t *p,unsigned n){
    if(n>ld_offer.packed-ld_seen)return 0;
    while(n){
        unsigned i=ld_seen/LD_SECTOR_DATA,off=ld_seen%LD_SECTOR_DATA;
        uint8_t *dst=i?ota.sector:ota.header;
        unsigned take=LD_SECTOR_DATA-off;
        if(take>n)take=n;
        if(!off)memset(dst,0,LD_SECTOR_DATA);
        memcpy(dst+off,p,take);p+=take;n-=take;ld_seen+=take;
        if(i && (off+take==LD_SECTOR_DATA || ld_seen==ld_offer.packed) && !ld_write(i,dst))return 0;
    }
    return 1;
}
static int ld_commit(void){
    if(!ld_count || ld_seen!=ld_offer.packed)return 0;
    // Hash compressed bytes before publishing the first sector.
    uint8_t digest[32];
    mbedtls_sha256_context ctx;mbedtls_sha256_init(&ctx);
    int ok=!mbedtls_sha256_starts(&ctx,0);
    for(unsigned i=0,n=ld_seen;ok && n;i++){
        unsigned take=n>LD_SECTOR_DATA?LD_SECTOR_DATA:n;
        const uint8_t *p=i?cache_at(package_off(ld_dest[i])+256):ota.header;
        ok=!mbedtls_sha256_update(&ctx,p,take);n-=take;
    }
    ok=ok && !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,ld_offer.packed_sha,32);
    mbedtls_sha256_free(&ctx);
    if(!ok || !ld_write(0,ota.header) || !ld_check(&ld_offer,ld_dest))return 0;
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        if(ld_owned(i) && !memchr(ld_dest,i,ld_count))cache_write(package_off(i),NULL,4096);
    }
    return 1; // The next boot rescans and authenticates the new map.
}
// Core 1 only reads the map published before multicore launch.
static const uint8_t *loader_reply(const uint8_t *q,uint8_t *r){
    unsigned op=wire32(q+8);
    if(!memcmp(q+4,"LD02",4)){
        if(!ld_available || !op || op>(ld_active.packed+LD_BULK-1)/LD_BULK)return NULL;
        unsigned pos=(op-1)*LD_BULK, left=ld_active.packed-pos;
        if(left>LD_BULK)left=LD_BULK;
        // The page number doubles as the reply tag. Skip sector metadata
        // even when adjacent logical sectors occupy unrelated flash slots.
        memcpy(r,"\xff\xe0\xc0\x81LD02",8);
        memcpy(r+8,q+8,4);
        uint8_t *dst=r+12;
        while(left){
            unsigned off=pos%LD_SECTOR_DATA,n=LD_SECTOR_DATA-off;
            if(n>left)n=left;
            memcpy(dst,cache_at(package_off(ld_slots[pos/LD_SECTOR_DATA])+256+off),n);
            dst+=n;pos+=n;left-=n;
        }
        memset(dst,0,(size_t)(r+12+LD_BULK-dst));
        return r;
    }
    memset(r,0,208);
    memcpy(r,"\x33\xe0\xc0\x81LD01",8);
    memcpy(r+8,q+12,4);memcpy(r+12,q+8,4);
    if(!ld_available)return r;
    if(!op){
        memcpy(r+16,&ld_active,sizeof ld_active);
        // The Pico already enforced the signed minimum. Older bootstraps
        // expect reserved bytes to be zero and check both payload hashes.
        memset(r+16+offsetof(loader_manifest,min_fw),0,4);
    }
    else if(op<=(ld_active.packed+LD_PAGE-1)/LD_PAGE){
        unsigned pos=(op-1)*LD_PAGE;
        memcpy(r+16,cache_at(package_off(ld_slots[pos/LD_SECTOR_DATA])+256+pos%LD_SECTOR_DATA),LD_PAGE);
    }
    return r;
}
