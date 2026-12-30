#pragma once
#include "loader_wire.h"
// Each sector has one ownership page and twenty Maple pages. The signed
// descriptor in sector zero commits the whole set. Other sectors use its hash.
typedef struct {
    uint8_t magic[8];
    uint32_t index;
    loader_manifest h;
    uint8_t map[44];
    uint32_t version,firmware;
} loader_sector;
_Static_assert(sizeof(loader_sector)==256 && LD_SECTOR_DATA+256==4096,"loader layout");
_Static_assert(PACKAGE_SECTORS>=LD_FLASH_PAGES+11,"retain package and redirect space");
static loader_manifest ld_active,ld_offer;
static uint8_t ld_slots[LD_FLASH_PAGES],ld_dest[LD_FLASH_PAGES];
static unsigned ld_count,ld_seen;
static atomic_bool ld_available;
// IDs below PACKAGE_SECTORS denote shared cache sectors. Higher IDs
// denote the reserved end of bank A or B. Never address a vendor sector.
#define LD_A PACKAGE_SECTORS
#define LD_B (LD_A+PAIR_TAIL)
_Static_assert(LD_B+PAIR_TAIL<255 && LD_FLASH_PAGES<=44,"loader sector IDs");
static unsigned ld_offset(unsigned id){
    if(id<LD_A)return package_off(id);
    return (id<LD_B?8192u:0x280000u)+PAIR_APP_LIMIT+(id-(id<LD_B?LD_A:LD_B))*4096u;
}
static const char *ld_magic(unsigned bank){return bank==LD_A?"M2W-LD0A":"M2W-LD0B";}
static unsigned ld_staging,ld_target_fw;
static bool ld_pair_valid;
static const loader_sector *ld_at(unsigned i){
    return (const loader_sector*)cache_at(ld_offset(i));
}
static int ld_owned(unsigned i){
    return !memcmp(ld_at(i)->magic,"M2W-LD01",8);
}
static int ld_verify(const loader_manifest *h,const release_owner *o){
    uint8_t hash[32];
    loader_manifest wire=*h;
    if(o->rules.protocol){
        if(!(h->release&0x80000000u) || h->min_fw || !rules_valid(&o->rules) || !o->pub[0] ||
           mbedtls_sha256((const uint8_t*)&o->rules,sizeof o->rules,hash,0) ||
           memcmp(hash,h->reserved,sizeof h->reserved))return 0;
        memset(wire.reserved,0,sizeof wire.reserved);
    }else if(!same_owner(o,&(release_owner){0}))return 0;
    return loader_shape(&wire) && !mbedtls_sha256((const uint8_t*)h,128,hash,0) &&
        source_signature(o->pub[0]?o->pub:feed_key,hash,h->signature);
}
static int ld_signed(const loader_manifest *h){return ld_verify(h,&offer_ld);}
static int ld_matches(const release_owner *firmware,unsigned fw,const release_owner *loader,const loader_manifest *h){
    // Existing firmware has only a numeric floor. A user-authorized loader
    // must still explicitly accept that firmware. New pairs check both directions.
    return h->min_fw<=fw && accepts(loader,firmware,fw) &&
        (!firmware->rules.protocol || accepts(firmware,loader,h->release));
}
static int ld_policy(const uint8_t *buf,unsigned n,const source_item *source){
    memset(&offer_ld,0,sizeof offer_ld);
    if(n==sizeof(release_rules))memcpy(&offer_ld.rules,buf,n);
    else if(n)return 0;
    if(n && !rules_valid(&offer_ld.rules))return 0;
    if(source)return signing_key(source,ALLOW_LOADER,offer_ld.pub) && ld_signed(&ld_offer);
    // SD imports must use an authorized key too. The official key is built in.
    if(!n && ld_signed(&ld_offer))return 1;
    for(unsigned i=0;i<sources.count;i++){
        source_item *s=sources.items+i;
        if(s->enabled && signing_key(s,ALLOW_LOADER,offer_ld.pub) && ld_signed(&ld_offer))return 1;
    }
    return 0;
}
static int ld_selected(const loader_manifest *h){
    return feed_hash(h,sizeof *h,installed.selected);
}
static int ld_record(release_book *book){
    if(mbedtls_sha256((const uint8_t*)&ld_offer,sizeof ld_offer,book->selected,0))return 0;
    return remember(book,1,&offer_ld,ld_offer.generation,ld_offer.release,ld_offer.image_sha) &&
        declaration_ok(book,1,&offer_ld,ld_offer.generation,&ld_offer,128,1);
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
        ok=!memcmp(s->magic,map[0]<LD_A?"M2W-LD01":ld_magic(map[0]),8) && s->index==i && !memcmp(&s->h,h,sizeof *h) &&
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
        if(!s->index && s->h.generation>ld_active.generation &&
           (!memcmp(installed.selected,(uint8_t[32]){0},32) || ld_selected(&s->h)) &&
           ld_verify(&s->h,&installed.loader))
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
    ld_available=ld_matches(&installed.fw,M2W_FEED_RELEASE,&installed.loader,&ld_active) && ld_check(&ld_active,ld_slots);
}
static int ld_allowed(const loader_manifest *h){
    if(!ld_signed(h) || !declaration_ok(&installed,1,&offer_ld,h->generation,h,128,0))return 0;
    if(release_check(1,&offer_ld,h->generation,h->release,h->rollback,h->image_sha))return 0;
    if(!same_owner(&offer_ld,&installed.loader))return 1;
    if(h->generation==ld_active.generation)return !memcmp(h,&ld_active,128);
    return h->generation>ld_active.generation &&
        (h->release>=ld_active.release || h->rollback) &&
        (h->release!=ld_active.release || !memcmp(h->image_sha,ld_active.image_sha,32));
}
// Slot zero is the commit record. Its map is checked before any data
// access, and every sector must agree with the signed loader descriptor.
static int ld_pair_map(unsigned bank,unsigned version,unsigned minimum,unsigned fw,
                       loader_manifest *out,uint8_t *slots){
    const loader_sector *first=ld_at(bank);
    const loader_manifest *h=&first->h;
    if(memcmp(first->magic,ld_magic(bank),8) || first->index ||
       first->version!=version || first->firmware!=fw ||
       !ld_verify(h,version==ota.version+1 && bank==ld_staging && fw==ld_target_fw?&offer_ld:&installed.pair) ||
       h->min_fw>fw || h->release<minimum)return 0;
    unsigned count=ld_blocks(h->packed);
    for(unsigned i=0;i<count;i++){
        unsigned id=first->map[i];
        if(i<PAIR_TAIL?id!=bank+i:id>=PACKAGE_SECTORS)return 0;
    }
    if(!ld_check(h,first->map))return 0;
    *out=*h;memcpy(slots,first->map,count);return 1;
}
static void ld_select_pair(unsigned base,unsigned version,unsigned minimum,unsigned fw){
    loader_manifest h;uint8_t map[LD_FLASH_PAGES]={0};
    ld_pair_valid=!minimum;
    if(!minimum)return;
    unsigned bank=base==8192?LD_A:LD_B;
    if((base==8192 || base==0x280000) && ld_pair_map(bank,version,minimum,fw,&h,map)){
        ld_pair_valid=true;
        if(!ld_available || ld_selected(&h) || ld_active.release<minimum || (!ld_selected(&ld_active) && ld_active.generation<=h.generation)){
            installed.loader=installed.pair;
            ld_active=h;memcpy(ld_slots,map,sizeof map);ld_available=true;
        }
    }
    if(ld_active.release<minimum)ld_available=false;
}
static const char *ld_pair_issue(const feed_entry *e){
    if(!feed_paired(e) || e->size>PAIR_APP_LIMIT || !ld_allowed(&ld_offer))
        return "Loader release or generation rejected";
    if(!feed_hash(&ld_offer,sizeof ld_offer,e->loader_hash) || ld_offer.release!=e->recommended_loader)
        return "Loader index differs from the signed firmware requirement";
    if(ld_offer.release<e->minimum_loader || !ld_matches(&offer_fw,e->fw,&offer_ld,&ld_offer))
        return "Firmware and loader do not accept this publisher and version combination";
    return NULL;
}
static int ld_prepare_pair(const feed_entry *e){
    ld_staging=0;
    if(ota.version==UINT32_MAX || (ota.dest!=8192 && ota.dest!=0x280000) || ld_pair_issue(e))return 0;
    unsigned bank=ota.dest==8192?LD_A:LD_B;
    ld_count=ld_blocks(ld_offer.packed);ld_seen=0;
    memset(ld_dest,255,sizeof ld_dest);
    unsigned n=0;
    while(n<ld_count && n<PAIR_TAIL){ld_dest[n]=bank+n;n++;}
    // Reclaim standalone sectors only after a bank-owned loader has
    // replaced them. A live standalone loader must survive the entire trial.
    unsigned passes=ld_available && ld_slots[0]>=LD_A?4:3;
    for(unsigned pass=0;pass<passes && n<ld_count;pass++){
        for(unsigned i=0;i<PACKAGE_SECTORS && n<ld_count;i++){
            if(pass==0?!memcmp(ld_at(i)->magic,ld_magic(bank),8):
               pass==1?package_blank(i):pass==2?package_header(package_at(i)):ld_owned(i))ld_dest[n++]=i;
        }
    }
    if(n!=ld_count || ota_busy() || !cache_write(ota.dest,NULL,4096))return 0;
    ld_staging=bank;ld_target_fw=e->fw;
    return 1;
}
static int ld_prepare(void){
    ld_staging=0;
    if(ld_offer.release<M2W_MIN_LOADER)return 0;
    if(!ld_allowed(&ld_offer) || !ld_matches(&installed.fw,M2W_FEED_RELEASE,&offer_ld,&ld_offer))return 0;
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
    unsigned off=ld_offset(ld_dest[i]);
    loader_sector s={.magic="M2W-LD01",.index=i,.h=ld_offer};
    if(ld_staging){
        if(ota_busy())return 0;
        memcpy(s.magic,ld_magic(ld_staging),8);
        memcpy(s.map,ld_dest,sizeof ld_dest);
        s.version=ota.version+1;s.firmware=ld_target_fw;
    }else if(ld_slots[0]<LD_A)ld_available=false;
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
        const uint8_t *p=i?cache_at(ld_offset(ld_dest[i])+256):ota.header;
        ok=!mbedtls_sha256_update(&ctx,p,take);n-=take;
    }
    ok=ok && !mbedtls_sha256_finish(&ctx,digest) && !memcmp(digest,ld_offer.packed_sha,32);
    mbedtls_sha256_free(&ctx);
    if(!ok || !ld_write(0,ota.header) || !ld_check(&ld_offer,ld_dest))return 0;
    if(ld_staging){
        loader_manifest check;uint8_t map[LD_FLASH_PAGES];
        return ld_pair_map(ld_staging,ota.version+1,ld_offer.release,ld_target_fw,&check,map) &&
               !memcmp(&check,&ld_offer,sizeof check);
    }
    release_book book=installed;
    feed_record next=feeds;next.length=0;
    if(!ld_record(&book) || !save_book(next,NULL,&book))return 0;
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
            memcpy(dst,cache_at(ld_offset(ld_slots[pos/LD_SECTOR_DATA])+256+off),n);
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
        memset(r+16+offsetof(loader_manifest,min_fw),0,32);
    }
    else if(op<=(ld_active.packed+LD_PAGE-1)/LD_PAGE){
        unsigned pos=(op-1)*LD_PAGE;
        memcpy(r+16,cache_at(ld_offset(ld_slots[pos/LD_SECTOR_DATA])+256+pos%LD_SECTOR_DATA),LD_PAGE);
    }
    return r;
}
