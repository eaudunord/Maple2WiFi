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
#ifndef M2W_FEED_RELEASE
#define M2W_FEED_RELEASE 1
#endif
#ifndef PAIR_TEST
#define FEED_TEST
#endif
#define OTA_LIMIT (732u*1024u)
#ifdef CATALOG_TEST
static const uint8_t *loader_reply(const uint8_t *,uint8_t *);
#include "catalog_bus.h"
#else
#define BUNDLE_SIZE 32768
static uint8_t package_id[32];
static unsigned little(const uint8_t *p){unsigned n;memcpy(&n,p,4);return n;}
#endif
#define OTA_IMAGE 0x138
#define REBOOT2_FLAG_REBOOT_TYPE_FLASH_UPDATE 1
#define XIP_BASE 0x10000000
typedef unsigned ip_addr_t;
static uint8_t flash[4194304];
static struct {int ota,patch;} settings;
static struct {uint8_t header[4096],sector[4096];unsigned enabled,trial,version,dest;} ota;
static const uint8_t *cache_at(unsigned off){assert(off<sizeof flash);return flash+off;}
static int cache_write(unsigned off,const uint8_t *p,unsigned n){
    assert(off+n<=sizeof flash);
    if(p)memcpy(flash+off,p,n);else memset(flash+off,255,n);
    return 1;
}
static int package_shape(const uint8_t *p,unsigned n){return n==little(p+8) && !memcmp(p+16,package_id,32);}
static int ota_busy(void){return 0;}
static int ota_store(unsigned off,const uint8_t *p){
    assert(off%4096==0 && off+4096<=OTA_LIMIT);
    return cache_write(ota.dest+off,p,4096);
}
static jmp_buf reboot;
static int notices;
static void web_trial_notice(void);
static int rom_reboot(int mode,int ms,unsigned dest,int arg){
    assert(dest==XIP_BASE+ota.dest);
    longjmp(reboot,1);
}
#define panel_message(a,b) ((void)0)
#define tight_loop_contents() abort()
#ifdef PAIR_TEST
#include <stdatomic.h>
#define CACHE_END 0x212000u
#define M2W_DUAL_BOOT
static int authenticate_kind(int pkg,const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){return 0;}
#define package_shape cache_shape
#include "package_cache.h"
#undef package_shape
#ifndef CATALOG_TEST
static unsigned wire32(const uint8_t *p){return __builtin_bswap32(little(p));}
static uint8_t banks[2][BUNDLE_SIZE];
static unsigned current;
#endif
static unsigned sys_now(void){return 1;}
static void sntp_stop(void){}
static void feed_disconnect(void){}
static const char *disc_provider;
#endif
#ifdef CATALOG_TEST
#define package_shape cache_shape
#endif
#include "feed_https.h"
#ifdef CATALOG_TEST
#undef package_shape
#endif
static void web_trial_notice(void){
    assert(gh.committed && !gh.automatic && feeds.trial==ota.version+1);
    notices++;
}
static int receive_text(const char *s,unsigned step){
    size_t total=strlen(s);
    while(total){
        unsigned n=total<step?total:step;
        if(!feed_data((const uint8_t*)s,n))return 0;
        s+=n;total-=n;
    }
    return 1;
}
static void begin_http(void){
    memset(&gh,0,sizeof gh);gh.job=FEED_CHECK;
    assert(parse_url("https://example.org/root/",&gh.endpoint));
    strcpy(gh.target,"/root/device.txt");
}
static void response_tests(void){
    const char *valid[]={
        "HTTP/1.1 200 OK\r\ncontent-length: 5\r\n\r\nhello",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n2;key=value\r\nhe\r\n3\r\nllo\r\n0\r\nX-End: yes\r\n\r\n",
        "HTTP/1.0 200 OK\r\n\r\nhello"
    };
    for(unsigned i=0;i<3;i++)for(unsigned step=1;step<128;step++){
        begin_http();
        assert(receive_text(valid[i],step));
        assert(feed_finished()==(i!=2));
        gh.eof=true;
        assert(feed_finished() && gh.used==5 && !memcmp(gh.index,"hello",5));
    }
    begin_http();
    assert(receive_text("HTTP/1.1 103 Early Hints\r\nLink: </a>\r\n\r\n",1));
    assert(!feed_finished() && receive_text(valid[0],1) && feed_finished());
    const char *bad[]={
        "404 Not Found\r\n\r\n","200 OK\r\nContent-Length: 5\r\n\r\nhi",
        "200 OK\r\nContent-Length: 1\r\n\r\nhi",
        "200 OK\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nh",
        "200 OK\r\nContent-Length: 4294967296\r\n\r\n",
        "200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 4\r\n\r\n",
        "200 OK\r\nContent-Encoding: gzip\r\n\r\n",
        "200 OK\r\nTransfer-Encoding: chunked\r\n\r\n100000000\r\n",
        "200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nx\r\n",
        "200 OK\r\nTransfer-Encoding: chunked\r\n\r\n1\r\nxy\r\n0\r\n\r\n",
        "200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\nContent-Length: 5\r\n\r\n"
    };
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){
        begin_http();assert(receive_text("HTTP/1.1 ",1));
        int ok=receive_text(bad[i],1);
        gh.eof=true;assert(!ok || !feed_finished());
    }
    begin_http();
    assert(receive_text("HTTP/1.1 200 OK\r\n",2));
    for(int i=0;i<500;i++)assert(receive_text("X-Sample: metadata\r\n",5));
    assert(receive_text("Content-Length: 1\r\n\r\nx",1) && feed_finished());
    begin_http();
    for(int i=0;i<4;i++){
        assert(receive_text("HTTP/1.1 302 Found\r\nLocation: ../channel?q=1#ignored\r\n\r\ndiscard",3));
        assert(gh.http.phase==H_MOVE && !gh.used);
        assert(feed_redirect()==(i<3));
        assert(!strcmp(gh.target,"/channel?q=1"));
    }
    begin_http();
    assert(receive_text("HTTP/1.1 307 OK\r\nLocation: https://cdn.example.org:8443/file?id=2\r\n\r\n",1));
    assert(feed_redirect() && !strcmp(gh.endpoint.host,"cdn.example.org") && gh.endpoint.port==8443);
    assert(!strcmp(gh.target,"/file?id=2") && receive_text(valid[1],1) && feed_finished());
    begin_http();strcpy(gh.http.location,"http://example.org/file");assert(!feed_redirect());
    begin_http();assert(parse_url("http://host.local:8000/",&gh.endpoint));
    strcpy(gh.http.location,"http://other.local:8000/file");assert(!feed_redirect());
    strcpy(gh.http.location,"http://host.local:8000/file");assert(feed_redirect());
    puts("HTTP body framing, fragmentation, truncation, large headers and redirects passed");
}
static void stream(unsigned job,const char *path){
    memset(&gh,0,sizeof gh);gh.job=job;
    FILE *f=fopen(path,"rb");assert(f);
    const int chunks=job==FEED_FW && ota.dest==0x280000;
    const char *h=chunks?"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n":
        "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n";
    while(*h)assert(feed_data((const uint8_t*)h++,1));
    uint8_t buf[1371];size_t n;
    while((n=fread(buf,1,sizeof buf,f))){
        if(chunks){
            char line[32];snprintf(line,sizeof line,"%x\r\n",(unsigned)n);
            assert(receive_text(line,1));
        }
        assert(feed_data(buf,n));
        if(chunks)assert(receive_text("\r\n",1));
    }
    if(chunks)assert(receive_text("0\r\n\r\n",1));
    gh.eof=true;assert(feed_finished());
    fclose(f);
}
static void trial(unsigned dest,const char *path){
    ota.dest=dest;ota.version=0x10020;ota.enabled=1;
    notices=0;stream(FEED_FW,path);
    assert(little(flash+dest)==UINT32_MAX);
    flash[dest+4200]^=1;
    assert(!feed_install() && !strcmp(gh.error,"Firmware hash or header mismatch"));
    flash[dest+4200]^=1;
    assert(!notices);
    if(!setjmp(reboot)){feed_install();abort();}
    assert(notices==1 && !gh.committed);
    assert(little(flash+dest+OTA_IMAGE+12)==ota.version+1);
}
int main(int argc,char **argv){
    response_tests();
    assert(argc==4 || argc==3);memset(flash,255,sizeof flash);
    feed_restore();
    assert(sources.count==1 && next_source(0,0)==0 && next_source(0,1)==-1);
    char cfg[]="16384|1;3|Local|http://192.168.1.5:8080/|;1|@sd||;1|@||;";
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
        assert((!strncmp(gh.index,"M2W2 ",5) || !strncmp(gh.index,"M2W3 ",5)) && release_path(root,sizeof root,verified_tag));
        assert(strstr(root,"/refs/tags/") && strstr(root,verified_tag));
        assert(feed_fw_available(&e));
        feeds.seen=e;
        feeds.seen.generation++;
        assert(!feed_decode(gh.index,gh.used,&e) && strstr(feed_reason,"Older"));
        assert(decode_channel(gh.index,gh.used,&e,&sources.items[1],1) && verified_tag[0]);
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
