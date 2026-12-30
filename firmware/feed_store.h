#pragma once
#include "stock_layout.h"
#include "bulk.h"
#include "sources.h"
#include "mbedtls/ecdsa.h"
#include "feed_key.h"
// The bootstrap installer identifies as build 1 so it can exercise the first
// signed upgrade. A release identifies itself even after a factory reset.
#ifndef M2W_FEED_RELEASE
#define M2W_FEED_RELEASE 5
#endif
#ifndef M2W_MIN_LOADER
#define M2W_MIN_LOADER 0
#endif
// Each firmware bank owns its last 22 sectors when it requires a loader.
#define PAIR_TAIL 22u
#define PAIR_APP_LIMIT (OTA_LIMIT-PAIR_TAIL*4096u)
#define FEED_BASE (DUAL_PREF+8192u)
#define FEED_SLOT 12288u
#define FEED_MAX 8192u
_Static_assert(FEED_BASE+2*FEED_SLOT==DUAL_STOCK,"source cache bounds");
typedef struct {
    uint32_t generation,fw,rollback,size;
    uint8_t hash[32];
    // M2W1 patch fields and M2W3 dependency fields are mutually exclusive.
    union {
        struct {uint32_t patch,undo,bytes;uint8_t disc[32];};
        struct {uint32_t marker,minimum_loader,recommended_loader;uint8_t loader_hash[32];};
    };
    uint8_t digest[32];
} feed_entry;
typedef struct {
    uint32_t serial,github,first;
    // Old automatic was a little-endian word with three unused high bytes.
    uint8_t automatic;
    bulk_config bulk;
    uint32_t installed,trial,attempt;
    feed_entry seen;
    uint32_t length,version;
    uint8_t sha[32];
    uint8_t checksum[32];
} feed_record;
_Static_assert(offsetof(feed_record,installed)==16,"settings offsets");
_Static_assert(sizeof(feed_record)<=256,"source settings page");
static feed_record feeds;
static unsigned feed_addr;
static int feed_hash(const void *p,size_t n,const uint8_t *expected){
    unsigned char hash[32];
    return !mbedtls_sha256(p,n,hash,0) && !memcmp(hash,expected,32);
}
static int feed_from_hex(const char *s,uint8_t *out,unsigned n){
    for(unsigned i=0;i<2*n;i++){
        unsigned c=s[i];
        if(c>='0' && c<='9')c-='0';
        else if(c>='a' && c<='f')c=c-'a'+10;
        else return 0;
        if(i&1)out[i/2]|=c;
        else out[i/2]=c*16;
    }
    return 1;
}
static int feed_number(const char **s,uint32_t *out){
    const char *p=*s;
    uint32_t n=0;
    while(*p>='0' && *p<='9'){
        unsigned d=*p-'0';
        if(n>(UINT32_MAX-d)/10)return 0;
        n=n*10+d;p++;
    }
    if(p==*s || *p!=' ')return 0;
    *s=p+1;*out=n;return 1;
}
static int source_signature(const uint8_t pub[65],const uint8_t hash[32],const uint8_t sig[64]){
    mbedtls_ecp_group group;mbedtls_ecp_point key;mbedtls_mpi r,s;
    mbedtls_ecp_group_init(&group);mbedtls_ecp_point_init(&key);
    mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    int ok=!mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1) &&
        !mbedtls_ecp_point_read_binary(&group,&key,pub,65) &&
        !mbedtls_ecp_check_pubkey(&group,&key) &&
        !mbedtls_mpi_read_binary(&r,sig,32) && !mbedtls_mpi_read_binary(&s,sig+32,32) &&
        !mbedtls_ecdsa_verify(&group,hash,32,&key,&r,&s);
    mbedtls_mpi_free(&s);mbedtls_mpi_free(&r);
    mbedtls_ecp_point_free(&key);mbedtls_ecp_group_free(&group);
    return ok;
}
static int device_signature(const uint8_t hash[32],const uint8_t sig[64]){
    return source_signature(feed_key,hash,sig);
}
#include "release_policy.h"
// Keep the saved key until an authenticated Save explicitly approves the new
// source or change. Priority changes and reductions in access need no prompt.
static int trust_changes(const source_list *next,const char *consent){
    for(unsigned i=0;i<next->count;i++){
        const source_item *s=next->items+i,*old=NULL;
        if(s->official)continue;
        for(unsigned j=0;j<sources.count;j++)
            if(!strcmp(sources.items[j].url,s->url))old=sources.items+j;
        if(old && !strcmp(old->key,s->key) && !strcmp(old->name,s->name) &&
           custom_updates(old)==custom_updates(s) && !(permissions(s)&~permissions(old)))continue;
        if(strlen(consent)!=next->count || consent[i]!='1' || (!s->key[0] && !old))return 0;
        if(s->key[0]){
            uint8_t pub[65];
            mbedtls_ecp_group group;mbedtls_ecp_point point;
            mbedtls_ecp_group_init(&group);mbedtls_ecp_point_init(&point);
            int valid=feed_from_hex(s->key,pub,65) &&
                !mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1) &&
                !mbedtls_ecp_point_read_binary(&group,&point,pub,65) &&
                !mbedtls_ecp_check_pubkey(&group,&point);
            mbedtls_ecp_point_free(&point);mbedtls_ecp_group_free(&group);
            if(!valid)return 0;
        }
    }
    return 1;
}
static const char *feed_reason;
static int signing_key(const source_item *s,unsigned capability,uint8_t pub[65]){
    if(!(permissions(s)&capability))return 0;
    if(s->key[0] && (capability==ALLOW_PATCH || custom_updates(s)))
        return feed_from_hex(s->key,pub,65);
    memcpy(pub,feed_key,65);return 1;
}
// The signed channel selects a single immutable tag. Retain the original
// record layout so existing preferences and trial history survive upgrades.
static char verified_tag[49];
static int decode_channel(const char *buf,unsigned len,feed_entry *e,const source_item *src,int catalog){
    feed_reason="Malformed release channel";
    memset(&offer_fw,0,sizeof offer_fw);
    verified_tag[0]=0;
    if(len<210 || len>1024)return 0;
    int v4=!memcmp(buf,"M2W4 ",5);
    int paired=v4 || !memcmp(buf,"M2W3 ",5);
    int channel=paired || !memcmp(buf,"M2W2 ",5);
    if((!channel && (len<330 || memcmp(buf,"M2W1 ",5))) || buf[len-1]!='\n' || buf[len-130]!='\n')return 0;
    uint8_t sig[64],hash[32];
    if(!feed_from_hex(buf+len-129,sig,64) ||
       mbedtls_sha256((const uint8_t*)buf,len-129,hash,0))return 0;
    if(!signing_key(src,catalog?ALLOW_PATCH:ALLOW_FW,offer_fw.pub)){
        feed_reason="Source permission denied";return 0;
    }
    if(!source_signature(offer_fw.pub,hash,sig)){
        feed_reason="Signature mismatch. Check the source before trusting any changes.";return 0;
    }
    if(!v4 && memcmp(offer_fw.pub,feed_key,65)){
        feed_reason="Third-party firmware needs signed dependencies";return 0;
    }
    const char *p=buf+5;
    if(!feed_number(&p,&e->generation) || !feed_number(&p,&e->fw) ||
       !feed_number(&p,&e->rollback) || !feed_number(&p,&e->size) ||
       p+65>buf+len-129 || !feed_from_hex(p,e->hash,32) || p[64]!=' ')return 0;
    p+=65;
    if(channel){
        e->patch=e->undo=e->bytes=0;
        memset(e->disc,0,32);
        const char *end=buf+len-130;
        if(paired && (!feed_number(&p,&e->minimum_loader) || !e->minimum_loader ||
           !feed_number(&p,&e->recommended_loader) || e->recommended_loader<e->minimum_loader ||
           e->size>PAIR_APP_LIMIT || end-p<66 || p[64]!=' ' || !feed_from_hex(p,e->loader_hash,32)))return 0;
        if(paired)p+=65;
        if(v4){
            if(e->minimum_loader!=1 || !(e->fw&0x80000000u))return 0;
            size_t n=2*sizeof(release_rules);
            if(end-p<=(int)n || p[n]!=' ' || !feed_from_hex(p,(uint8_t*)&offer_fw.rules,n/2) ||
               !rules_valid(&offer_fw.rules))return 0;
            p+=n+1;
        }
        const feed_entry *last=&feeds.seen;
        if(p>=end || end-p>=sizeof verified_tag || !e->generation || !e->fw ||
           e->rollback>1 || e->size<=4096 || e->size>OTA_LIMIT || (e->size%256))return 0;
        for(const char *c=p;c<end;c++)
            if(!((*c>='a' && *c<='z') || (*c>='A' && *c<='Z') ||
                 (*c>='0' && *c<='9') || (c>p && (*c=='-' || *c=='_' || *c=='.'))))return 0;
        if(mbedtls_sha256((const uint8_t*)p,end-p,e->digest,0))return 0;
        if(!catalog){
            feed_reason=release_check(0,&offer_fw,e->generation,e->fw,e->rollback,e->hash);
            if(!feed_reason && !declaration_ok(&installed,0,&offer_fw,e->generation,e,sizeof *e,0))
                feed_reason="Conflicting signed declaration";
            if(!feed_reason && last->generation && same_owner(&offer_fw,&installed.fw)){
                if(e->generation<last->generation || (e->fw<last->fw && !e->rollback))
                    feed_reason="Older signed release. No update needed.";
                else if(e->generation==last->generation && memcmp(e,last,sizeof *e))
                    feed_reason="Conflicting generation";
                else if(e->fw==last->fw && memcmp(e->hash,last->hash,32))
                    feed_reason="Version content changed";
            }
            if(feed_reason)return 0;
        }
        memcpy(verified_tag,p,end-p);verified_tag[end-p]=0;
        return 1;
    }
    if(catalog || !same_owner(&installed.fw,&offer_fw))return 0;
    if(!feed_number(&p,&e->patch) || !feed_number(&p,&e->undo) ||
       !feed_number(&p,&e->bytes) || p+129!=buf+len-130 || p[64]!=' ' ||
       !feed_from_hex(p,e->disc,32) || !feed_from_hex(p+65,e->digest,32))return 0;
    const feed_entry *prev=&feeds.seen;
    return e->generation && e->fw && e->patch && e->rollback<=1 && e->undo<=1 &&
        e->size>4096 && e->size<=OTA_LIMIT && !(e->size%256) &&
        e->bytes>128 && e->bytes<=FEED_MAX &&
        (e->generation>prev->generation || !memcmp(e,prev,sizeof *e)) &&
        (e->fw>=prev->fw || e->rollback) &&
        (e->patch>=prev->patch || e->undo) &&
        (e->fw!=prev->fw || !memcmp(e->hash,prev->hash,32)) &&
        (e->patch!=prev->patch || !memcmp(e->digest,prev->digest,32));
}
static int feed_decode(const char *buf,unsigned len,feed_entry *e){
    return decode_channel(buf,len,e,&(source_item){0},0);
}
// A newer local firmware can still use the signed patch catalog.
static int feed_paired(const feed_entry *e){return !e->patch && e->minimum_loader;}
static int feed_fw_available(const feed_entry *e){
    return !same_owner(&installed.fw,&offer_fw) || e->fw>feeds.installed || (e->rollback && e->fw<feeds.installed);
}
static int feed_owned(unsigned off){
    return !memcmp(cache_at(off),"M2W-FD01",8);
}
static const source_page *source_at(unsigned off){return (const source_page*)cache_at(off+512);}
static int source_valid(unsigned off){
    const source_page *p=source_at(off);
    return !memcmp(p->data.magic,"M2W-SRC1",8) && p->data.list.count && p->data.list.count<=SOURCE_COUNT &&
        feed_hash(&p->data.list,sizeof sources,p->data.digest);
}
// When no legacy package is present, the second sector stores the signed
// release history. The existing record checksum covers its digest.
#define BOOK_MAGIC 0x314b4f42u
static int book_read(unsigned off,const feed_record *r,release_book *book){
    memset(book,0,sizeof *book);
    if(r->length || r->version!=BOOK_MAGIC){
        if(r->seen.generation)remember(book,0,&book->fw,r->seen.generation,r->seen.fw,r->seen.hash);
        return 1;
    }
    if(!feed_hash(cache_at(off+4096),sizeof *book,r->sha))return 0;
    memcpy(book,cache_at(off+4096),sizeof *book);return 1;
}
static void feed_restore(void){
    memset(&installed,0,sizeof installed);
    source_defaults();
    feeds.automatic=settings.ota?2:0;
    for(unsigned off=FEED_BASE;off<DUAL_STOCK;off+=FEED_SLOT){
        if(!feed_owned(off))continue;
        const feed_record *r=(const feed_record*)cache_at(off+256);
        if(r->serial>feeds.serial && r->length<=FEED_MAX &&
           feed_hash(r,offsetof(feed_record,checksum),r->checksum) &&
           (!r->length || feed_hash(cache_at(off+4096),r->length,r->sha))){
            if(memcmp(source_at(off)->data.magic,"M2W-SRC1",8)==0 && !source_valid(off))continue;
            release_book book;
            if(!book_read(off,r,&book))continue;
            installed=book;feeds=*r;feed_addr=off;
            if(source_valid(off))sources=source_at(off)->data.list;
            else source_defaults();
        }
    }
    refresh_official();
    feeds.installed=M2W_FEED_RELEASE;
    if((feeds.automatic&3)==2 && (!settings.ota || !settings.patch))feeds.automatic&=4;
}
// The pending record is published before the ROM header. If the ROM
// selects the previous image, restore its feed policy but remember the
// failed generation so unattended checking does not loop.
static int feed_recover(unsigned running){
    if(!feeds.trial || feeds.trial==running)return 0;
    offer_fw=installed.fw;
    unsigned other=feed_addr==FEED_BASE?FEED_BASE+FEED_SLOT:FEED_BASE;
    const feed_record *old=(const feed_record*)cache_at(other+256);
    if(feed_owned(other) && old->serial<feeds.serial &&
       feed_hash(old,offsetof(feed_record,checksum),old->checksum) && book_read(other,old,&installed)){
        installed.attempt=publisher(&offer_fw);feeds.seen=old->seen;
    }
    else {memset(&feeds.seen,0,sizeof feeds.seen);memset(&installed,0,sizeof installed);}
    return 1;
}
static int save_book(feed_record next,const uint8_t *patch,const release_book *book){
    if(!next.length){
        next.version=BOOK_MAGIC;
        if(mbedtls_sha256((const uint8_t*)book,sizeof *book,next.sha,0))return 0;
    }
    if(!memcmp(&feeds,&next,sizeof next) && feed_addr && source_valid(feed_addr) && !memcmp(&source_at(feed_addr)->data.list,&sources,sizeof sources))return 1;
    unsigned off=feed_addr==FEED_BASE?FEED_BASE+FEED_SLOT:FEED_BASE;
    if(!feed_owned(off)){
        for(unsigned i=0;i<FEED_SLOT;i++)if(cache_at(off)[i]!=255)return 0;
    }
    next.serial=feeds.serial+1;
    if(!next.serial || next.length>FEED_MAX ||
       mbedtls_sha256((uint8_t*)&next,offsetof(feed_record,checksum),next.checksum,0))return 0;
    uint8_t page[256]="M2W-FD01";
    if(!cache_write(off,NULL,4096) || !cache_write(off,page,256))return 0;
    if(next.length){
        if(!patch)patch=cache_at(feed_addr+4096);
        for(unsigned i=0;i<next.length;i+=256){
            unsigned n=next.length-i;
            if(!(i%4096) && !cache_write(off+4096+i,NULL,4096))return 0;
            memset(page,0,256);memcpy(page,patch+i,n<256?n:256);
            if(!cache_write(off+4096+i,page,256))return 0;
        }
        if(!feed_hash(cache_at(off+4096),next.length,next.sha))return 0;
    }
    if(!next.length){
        if(!cache_write(off+4096,NULL,4096))return 0;
        for(unsigned i=0;i<sizeof *book;i+=256){
            memset(page,0,sizeof page);
            memcpy(page,(const uint8_t*)book+i,sizeof *book-i<256?sizeof *book-i:256);
            if(!cache_write(off+4096+i,page,256))return 0;
        }
        if(!feed_hash(cache_at(off+4096),sizeof *book,next.sha))return 0;
    }
    source_page sp={0};
    memcpy(sp.data.magic,"M2W-SRC1",8);sp.data.list=sources;
    if(mbedtls_sha256((uint8_t*)&sp.data.list,sizeof sources,sp.data.digest,0) ||
       !cache_write(off+512,sp.raw,sizeof sp) || !source_valid(off))return 0;
    memcpy(page,&next,sizeof next);
    if(!cache_write(off+256,page,256) || memcmp(cache_at(off+256),&next,sizeof next))return 0;
    feed_addr=off;feeds=next;installed=*book;return 1;
}
static int feed_save(feed_record next,const uint8_t *patch){
    return save_book(next,patch,&installed);
}
static int feed_match(void){
    return feeds.github && feeds.length && !memcmp(cache_at(feed_addr+4096+16),package_id,32);
}
static int feed_load(uint8_t *buf){
    if(!feed_match())return 0;
    const uint8_t *p=cache_at(feed_addr+4096);
    if(!feed_hash(p,feeds.length,feeds.sha) || !package_shape(p,feeds.length))return 0;
    memset(buf,0,BUNDLE_SIZE);memcpy(buf,p,feeds.length);
    return 1;
}
