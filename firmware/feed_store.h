#pragma once
#include "stock_layout.h"
#include "mbedtls/ecdsa.h"
#include "feed_key.h"
// The bootstrap installer identifies as build 1 so it can exercise the first
// signed upgrade. A release identifies itself even after a factory reset.
#ifndef M2W_FEED_RELEASE
#define M2W_FEED_RELEASE 2
#endif
#define FEED_BASE (DUAL_PREF+8192u)
#define FEED_SLOT 12288u
#define FEED_MAX 8192u
_Static_assert(FEED_BASE+2*FEED_SLOT==DUAL_STOCK,"source cache bounds");
typedef struct {
    uint32_t generation,fw,rollback,size;
    uint8_t hash[32];
    uint32_t patch,undo,bytes;
    uint8_t disc[32],digest[32];
} feed_entry;
typedef struct {
    uint32_t serial,github,first,automatic,installed,trial,attempt;
    feed_entry seen;
    uint32_t length,version;
    uint8_t sha[32];
    uint8_t checksum[32];
} feed_record;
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
static int feed_decode(const char *buf,unsigned len,feed_entry *e){
    if(len<330 || len>512 || memcmp(buf,"M2W1 ",5) || buf[len-1]!='\n' || buf[len-130]!='\n')return 0;
    uint8_t sig[64],hash[32];
    if(!feed_from_hex(buf+len-129,sig,64) ||
       mbedtls_sha256((const uint8_t*)buf,len-129,hash,0))return 0;
    mbedtls_ecp_group group;mbedtls_ecp_point key;mbedtls_mpi r,s;
    mbedtls_ecp_group_init(&group);mbedtls_ecp_point_init(&key);
    mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    int ok=!mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1) &&
        !mbedtls_ecp_point_read_binary(&group,&key,feed_key,sizeof feed_key) &&
        !mbedtls_mpi_read_binary(&r,sig,32) && !mbedtls_mpi_read_binary(&s,sig+32,32) &&
        !mbedtls_ecdsa_verify(&group,hash,32,&key,&r,&s);
    mbedtls_mpi_free(&s);mbedtls_mpi_free(&r);
    mbedtls_ecp_point_free(&key);mbedtls_ecp_group_free(&group);
    if(!ok)return 0;
    const char *p=buf+5;
    if(!feed_number(&p,&e->generation) || !feed_number(&p,&e->fw) ||
       !feed_number(&p,&e->rollback) || !feed_number(&p,&e->size) ||
       p+65>buf+len-129 || !feed_from_hex(p,e->hash,32) || p[64]!=' ')return 0;
    p+=65;
    if(!feed_number(&p,&e->patch) || !feed_number(&p,&e->undo) ||
       !feed_number(&p,&e->bytes) || p+129!=buf+len-130 || p[64]!=' ' ||
       !feed_from_hex(p,e->disc,32) || !feed_from_hex(p+65,e->digest,32))return 0;
    const feed_entry *prev=&feeds.seen;
    return e->generation && e->fw && e->patch && e->rollback<=1 && e->undo<=1 &&
        e->size>4096 && e->size<=OTA_LIMIT && !(e->size%256) &&
        e->bytes>128 && e->bytes<=FEED_MAX &&
        (e->generation>prev->generation || !memcmp(e,prev,sizeof *e)) &&
        (e->fw>=prev->fw || e->rollback) && (e->fw>=feeds.installed || e->rollback) &&
        (e->patch>=prev->patch || e->undo) &&
        (e->fw!=prev->fw || !memcmp(e->hash,prev->hash,32)) &&
        (e->patch!=prev->patch || !memcmp(e->digest,prev->digest,32));
}
static int feed_owned(unsigned off){
    return !memcmp(cache_at(off),"M2W-FD01",8);
}
static void feed_restore(void){
    feeds.automatic=settings.ota?2:0;
    for(unsigned off=FEED_BASE;off<DUAL_STOCK;off+=FEED_SLOT){
        if(!feed_owned(off))continue;
        const feed_record *r=(const feed_record*)cache_at(off+256);
        if(r->serial>feeds.serial && r->length<=FEED_MAX &&
           feed_hash(r,offsetof(feed_record,checksum),r->checksum) &&
           (!r->length || feed_hash(cache_at(off+4096),r->length,r->sha))){
            feeds=*r;feed_addr=off;
        }
    }
    feeds.installed=M2W_FEED_RELEASE;
    if(feeds.automatic==2 && (!settings.ota || !settings.patch))feeds.automatic=0;
}
static int feed_save(feed_record next,const uint8_t *patch){
    if(!memcmp(&feeds,&next,sizeof next) && feed_addr)return 1;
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
    memcpy(page,&next,sizeof next);
    if(!cache_write(off+256,page,256) || memcmp(cache_at(off+256),&next,sizeof next))return 0;
    feed_addr=off;feeds=next;return 1;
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
