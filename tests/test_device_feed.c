// Host-side simulation of the exact signed feed decoder and OTA flash writer.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "mbedtls/sha256.h"
#define M2W_FEED_RELEASE 1
#define FEED_TEST
#define OTA_LIMIT (732u*1024u)
#define BUNDLE_SIZE 32768
#define OTA_IMAGE 0x138
#define REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE 1
#define XIP_BASE 0x10000000
typedef unsigned ip_addr_t;
static uint8_t flash[4194304],package_id[32];
static struct {int ota,patch;} settings;
static struct {uint8_t header[4096],sector[4096];unsigned enabled,trial,version,dest;} ota;
static const uint8_t *cache_at(unsigned off){assert(off<sizeof flash);return flash+off;}
static int cache_write(unsigned off,const uint8_t *p,unsigned n){
    assert(off+n<=sizeof flash);
    if(p)memcpy(flash+off,p,n);else memset(flash+off,255,n);
    return 1;
}
static unsigned little(const uint8_t *p){unsigned n;memcpy(&n,p,4);return n;}
static int package_shape(const uint8_t *p,unsigned n){return n==little(p+8) && !memcmp(p+16,package_id,32);}
static int ota_busy(void){return 0;}
static int ota_store(unsigned off,const uint8_t *p){
    assert(off%4096==0 && off+4096<=OTA_LIMIT);
    return cache_write(ota.dest+off,p,4096);
}
static jmp_buf reboot;
static int rom_reboot(int mode,int ms,unsigned dest,int arg){
    assert(dest==XIP_BASE+ota.dest);
    longjmp(reboot,1);
}
#define panel_message(a,b) ((void)0)
#define tight_loop_contents() abort()
#include "feed_https.h"
static void stream(unsigned job,const char *path){
    memset(&gh,0,sizeof gh);gh.job=job;
    FILE *f=fopen(path,"rb");assert(f);
    const char *h="HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n";
    while(*h)assert(feed_data((const uint8_t*)h++,1));
    uint8_t buf[1371];size_t n;
    while((n=fread(buf,1,sizeof buf,f)))if(!feed_data(buf,n)){fprintf(stderr,"job %u used %u size %u bytes %u\n",job,gh.used,feeds.seen.size,feeds.seen.bytes);abort();}
    fclose(f);
}
static void trial(unsigned dest,const char *path){
    ota.dest=dest;ota.version=0x10020;ota.enabled=1;
    stream(FEED_FW,path);
    assert(little(flash+dest)==UINT32_MAX);
    flash[dest+4200]^=1;
    assert(!feed_install());
    flash[dest+4200]^=1;
    if(!setjmp(reboot)){feed_install();abort();}
    assert(little(flash+dest+OTA_IMAGE+12)==ota.version+1);
}
int main(int argc,char **argv){
    assert(argc==4 || argc==3);memset(flash,255,sizeof flash);
    feed_restore();
    assert(sources.count==1 && next_source(0,0)==0 && next_source(0,1)==-1);
    char cfg[]="16384|1;3|Local|http://192.168.1.5:8080/|;1|@||;";
    char duplicate[]="4|0;1|@||;1|@||;";
    char wrong[]="4|1;1|@||;1|Local|ftp://host/|;";
    source_list tmp;
    assert(!sources_parse(&tmp,duplicate) && !sources_parse(&tmp,wrong));
    assert(sources_parse(&sources,cfg) && sources.count==2 && sources.sd_log);
    assert(next_source(1,1)==-1 && next_source(0,1)==0 && next_source(1,0)==1);
    source_url u;
    assert(parse_url(sources.items[0].url,&u) && u.port==8080 && !u.tls);
    stream(FEED_CHECK,argv[1]);
    feed_entry e={0};
    assert(feed_decode(gh.index,gh.used,&e));
    if(argc==3){
        char root[96];
        assert(!strncmp(gh.index,"M2W2 ",5) && release_path(root,sizeof root,verified_tag));
        assert(strstr(root,"/refs/tags/") && strstr(root,verified_tag));
        assert(feed_fw_available(&e));
        feeds.seen=e;
        assert(feed_decode(gh.index,gh.used,&e));
        gh.index[gh.used-131]^=1;
        assert(!feed_decode(gh.index,gh.used,&e) && !*verified_tag);
        strcpy(sources.items[1].url,"https://example.org/old/");
        assert(feed_save(feeds,NULL));
        memset(&feeds,0,sizeof feeds);feed_restore();
        assert(!strcmp(sources.items[1].url,OFFICIAL_URL) && sources.items[0].automatic);
        trial(8192,argv[2]);trial(0x280000,argv[2]);
        puts("Signed channel, tag tampering, preference migration and both trial slots passed");
        return 0;
    }
    feeds.installed=e.fw+1;
    assert(feed_decode(gh.index,gh.used,&e) && !feed_fw_available(&e));
    e.rollback=1;assert(feed_fw_available(&e));e.rollback=0;
    feeds.installed=M2W_FEED_RELEASE;
    gh.index[5]^=1;assert(!feed_decode(gh.index,gh.used,&e));gh.index[5]^=1;
    feeds.seen.generation=e.generation+1;assert(!feed_decode(gh.index,gh.used,&e));
    feeds.seen=e;
    feed_record r=feeds;r.github=r.first=1;r.seen=e;r.length=e.bytes;
    assert(bulk_default(r.bulk)==512 && bulk_limit(r.bulk)==1012 && !r.bulk.locked);
    assert(bulk_parse(&r.bulk,"256","768","0"));
    memcpy(r.sha,e.digest,32);memcpy(package_id,e.disc,32);
    stream(FEED_PATCH,argv[2]);assert(gh.used==e.bytes && gh.used<=4096);
    assert(feed_save(r,ota.header));
    uint8_t buf[BUNDLE_SIZE];assert(github_first() && feed_load(buf));
    assert(!memcmp(buf,ota.header,gh.used));
    source_defaults();r=feeds;r.first=0;assert(feed_save(r,NULL));assert(!github_first() && feed_load(buf));
    flash[feed_addr+256]^=1;memset(&feeds,0,sizeof feeds);feed_restore();
    assert(github_first() && feed_load(buf));
    assert(sources.count==2 && sources.sd_log && !strcmp(sources.items[0].name,"Local"));
    assert(bulk_default(feeds.bulk)==256 && bulk_limit(feeds.bulk)==768 && feeds.bulk.locked);
    trial(8192,argv[3]);trial(0x280000,argv[3]);
    puts("Signed feed, rejection, priority, interrupted save and both trial slots passed");
}
