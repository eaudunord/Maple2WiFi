// Exercise the device flash cache, Maple frames and stage 1 decoder together.
#define M2W_FEED_RELEASE 2148073559u
#define package_shape test_shape
#define main device_feed_test_main
#include "test_device_feed.c"
#undef main
#undef package_shape
#include <stdatomic.h>
#define CACHE_END 0x212000u
#define M2W_DUAL_BOOT
static int authenticate_kind(int pkg,const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){return 0;}
#include "package_cache.h"
static unsigned wire32(const uint8_t *p){return __builtin_bswap32(little(p));}
#include "loader_store.h"
#include "../game/shared/loader_unpack.h"
static uint32_t rd(const uint8_t *p){return little(p);}
static void wr(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
#include "../game/shared/digest.h"

static void read_page(unsigned op,uint8_t *dest){
    uint8_t q[16]={0},r[208];
    memcpy(q+4,"LD01",4);wr(q+8,__builtin_bswap32(op));wr(q+12,0x78563412);
    assert(loader_reply(q,r)==r && !memcmp(r,"\x33\xe0\xc0\x81LD01",8));
    assert(wire32(r+8)==0x12345678 && wire32(r+12)==op);
    memcpy(dest,r+16,LD_PAGE);
}
static int install(const uint8_t *packed){
    assert(ld_prepare());
    while(ld_seen<ld_offer.packed){
        unsigned n=ld_offer.packed-ld_seen;
        if(!ld_append(packed+ld_seen,n>1371?1371:n))return 0;
    }
    return ld_commit();
}
static void coordinated(const uint8_t *wire){
    // Preserve the original standalone loader across B staging and ROM rollback.
    feed_entry target={.fw=6,.size=PAIR_APP_LIMIT,.minimum_loader=ld_offer.release,
                       .recommended_loader=ld_offer.release};
    assert(!mbedtls_sha256((const uint8_t*)&ld_offer,sizeof ld_offer,target.loader_hash,0));
    ota.dest=0x280000;ota.version=0x10000;
    target.loader_hash[0]^=1;assert(!ld_prepare_pair(&target));target.loader_hash[0]^=1;
    target.size+=256;assert(!ld_prepare_pair(&target));target.size-=256;
    target.minimum_loader++;assert(!ld_prepare_pair(&target));target.minimum_loader--;
    assert(ld_prepare_pair(&target));
    assert(ld_append(wire,ld_offer.packed-1) && !ld_commit());
    ld_restore();assert(ld_available && ld_slots[0]<LD_A && ld_check(&ld_active,ld_slots));
    assert(ld_prepare_pair(&target) && ld_append(wire,ld_offer.packed) && ld_commit());
    assert(ld_available && ld_slots[0]<LD_A && ld_check(&ld_active,ld_slots));
    ld_select_pair(ota.dest,ota.version+2,target.minimum_loader,6);assert(!ld_pair_valid);
    ld_select_pair(ota.dest,ota.version+1,target.minimum_loader,6);
    assert(ld_pair_valid && ld_available && ld_slots[0]==LD_B);
    uint8_t buf[LD_PAGE];read_page(1,buf);assert(!memcmp(wire,buf,sizeof buf));
    // Model a watchdog reset before purchase. The old bank sees no trial data.
    ld_restore();ld_select_pair(8192,ota.version,0,5);
    assert(ld_available && ld_slots[0]<LD_A && ld_check(&ld_active,ld_slots));
    ld_select_pair(ota.dest,ota.version+1,target.minimum_loader,6);
    assert(ld_pair_valid && ld_slots[0]==LD_B);
    ota.dest=8192;ota.version++;target.fw=7;
    assert(ld_prepare_pair(&target) && ld_append(wire,ld_offer.packed) && ld_commit());
    assert(ld_check(&ld_active,ld_slots));
    ld_select_pair(8192,ota.version+1,target.minimum_loader,7);
    assert(ld_pair_valid && ld_slots[0]==LD_A);
    unsigned bad=ld_offset(ld_slots[ld_count-1])+256;
    flash[bad]^=1;
    ld_restore();ld_select_pair(8192,ota.version+1,target.minimum_loader,7);
    assert(!ld_pair_valid);
    ld_restore();ld_select_pair(0x280000,ota.version,target.minimum_loader,6);
    assert(ld_pair_valid && ld_slots[0]==LD_B && ld_check(&ld_active,ld_slots));
    assert(flash[PACKAGE_BASE]==0x55);
    puts("Interrupted staging, bank A/B rollback, signed loader identity and corruption checks passed");
}
int main(int argc,char **argv){
    assert(argc==2);memset(flash,255,sizeof flash);feed_restore();
    static uint8_t wire[LD_PACKED_LIMIT],copy[LD_PACKED_LIMIT],raw[LD_IMAGE_LIMIT];
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(fread(&ld_offer,1,sizeof ld_offer,f)==LD_PAGE && ld_signed(&ld_offer));
    assert(fread(wire,1,sizeof wire,f)==ld_offer.packed);fclose(f);
    loader_manifest h;
    ld_restore();read_page(0,(uint8_t*)&h);assert(!loader_shape(&h));
    ld_offer.signature[0]^=1;assert(!ld_prepare());ld_offer.signature[0]^=1;
    ld_active.generation=ld_offer.generation+1;assert(!ld_prepare());ld_restore();
    memset(flash+PACKAGE_BASE,0x55,4096);
    assert(ld_prepare() && ld_append(wire,8192));
    ld_restore();assert(!ld_available);
    wire[500]^=1;assert(!install(wire));wire[500]^=1;
    assert(install(wire) && !ld_available);
    ld_restore();assert(ld_available);
    for(unsigned i=0;i<4096;i++)assert(flash[PACKAGE_BASE+i]==0x55);
    // The frozen LD01 header omits the policy already enforced by the Pico.
    loader_manifest expected=ld_offer;
    expected.min_fw=0;memset(expected.reserved,0,sizeof expected.reserved);
    read_page(0,(uint8_t*)&h);assert(loader_shape(&h) && !memcmp(&h,&expected,sizeof h));
    for(unsigned i=0;i<h.packed;i+=LD_PAGE)read_page(1+i/LD_PAGE,copy+i);
    assert(!memcmp(copy,wire,h.packed));
    uint8_t q[16]={0},r[1024];
    memcpy(q+4,"LD02",4);
    assert(!loader_reply(q,r));
    memset(copy,0,sizeof copy);
    unsigned pages=(h.packed+LD_BULK-1)/LD_BULK;
    for(unsigned i=0;i<pages;i++){
        unsigned n=h.packed-i*LD_BULK;
        if(n>LD_BULK)n=LD_BULK;
        wr(q+8,__builtin_bswap32(i+1));
        memset(r,0xa5,sizeof r);
        assert(loader_reply(q,r)==r && !memcmp(r,"\xff\xe0\xc0\x81LD02",8));
        assert(wire32(r+8)==i+1 && !memcmp(r+12,wire+i*LD_BULK,n));
        for(unsigned j=n;j<LD_BULK;j++)assert(!r[12+j]);
        memcpy(copy+i*LD_BULK,r+12,n);
    }
    wr(q+8,__builtin_bswap32(pages+1));assert(!loader_reply(q,r));
    wr(q+8,0xffffffffu);assert(!loader_reply(q,r));
    printf("LD02 verified %u pages of up to %u bytes\n",pages,LD_BULK);
    uint8_t digest[32];image_digest(copy,h.packed,digest);
    assert(!memcmp(digest,h.packed_sha,32));
    assert(!loader_unpack(copy,h.packed-1,raw,h.size));
    assert(!loader_unpack(copy,h.packed,raw,h.size-1));
    assert(loader_unpack(copy,h.packed,raw,h.size));
    image_digest(raw,h.size,digest);assert(!memcmp(digest,h.image_sha,32));
    assert(loader_mode(raw,h.size,h.mode,0) && !raw[h.mode+8]);
    assert(loader_mode(raw,h.size,h.mode,1) && raw[h.mode+8]);
    unsigned damaged=package_off(ld_slots[1])+256;
    flash[damaged]^=1;ld_restore();assert(!ld_available);
    flash[damaged]^=1;ld_restore();assert(ld_available);
    coordinated(wire);
    printf("Verified %u bytes over %u pages, both modes and corruption fallback\n",
           h.size,(h.packed+LD_PAGE-1)/LD_PAGE);
    return 0;
}
