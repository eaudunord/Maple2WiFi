// Native NOR flash model. Pipe the records from test_repository.py into stdin.
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "mbedtls/md.h"
#include "sd_settings.h"
#define CACHE_END 0x212000u
#define BUNDLE_SIZE 32768u
#define PICO_FLASH_SIZE_BYTES 0x400000u
static uint8_t flash[PICO_FLASH_SIZE_BYTES],package_id[32],secret[32]={3};
static int writes,fail;
static const uint8_t *cache_at(unsigned off){assert(off<sizeof flash);return flash+off;}
static int cache_write(unsigned off,const uint8_t *p,unsigned n){
    assert(off>=CACHE_END+4096 && off+n<=sizeof flash && !(off%256) && !(n%256));
    if(++writes==fail)return 0;
    if(!p){assert(n==4096 && !(off%4096));memset(flash+off,255,n);}
    else{
        for(unsigned i=0;i<n;i++)assert(flash[off+i]==255);
        memcpy(flash+off,p,n);
    }
    return 1;
}
static int sd_device_key(uint8_t *key){memcpy(key,secret,32);return 1;}
static void sd_random(uint8_t *dest,unsigned n){static unsigned nonce;memset(dest,++nonce,n);}
static uint32_t little(const uint8_t *p){uint32_t x;memcpy(&x,p,4);return x;}
static uint8_t pairing[32]={1};
static void tag_for(const uint8_t *b,const uint8_t *nonce,uint8_t *tag){
    static uint8_t msg[44+BUNDLE_SIZE];
    memcpy(msg,"GET3",4);memcpy(msg+4,nonce,8);memcpy(msg+12,package_id,32);
    memcpy(msg+44,b,BUNDLE_SIZE);
    assert(!mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),pairing,32,msg,sizeof msg,tag));
}
static int authenticate_kind(int kind,const uint8_t *b,const uint8_t *nonce,const uint8_t *tag){
    uint8_t expect[32];assert(kind==1);tag_for(b,nonce,expect);return !memcmp(expect,tag,32);
}
#include "package_cache.h"
#include "service_store.h"
#include "service_upload.h"


#define PROFILE_HOST_TEST
#define SD_HOST_TEST
#define SD_KEY_AT CACHE_END
static sd_settings settings;
static int sd_read_file(const char *name,void *buf,unsigned max){
    assert(strstr(name,"VPN") && max==12316);
    memset(buf,7,5678);return 5678;
}
static int sd_write_file(const char *p,const void *data,unsigned n,int existing){abort();}
#include "net_profiles.h"
static unsigned loader_seen,card_start,cache_victim_ready=1,deleted;
static struct ctrl {unsigned ctrl;} watchdog,*watchdog_hw=&watchdog;
#define WATCHDOG_CTRL_ENABLE_BITS 1
#define FR_OK 0
static unsigned sys_now(void){return 1;}
static void sleep_ms(int delay){}
static void panel_message(const char *a,const char *b){}
static int sd_mount(void){return 1;}
static void sd_unmount(void){}
static int f_unlink(const char *name){deleted++;return 0;}
#include "service_copy.h"

static void migration(void){
    memset(flash,255,sizeof flash);
    strcpy(settings.secret.ssid,"Mock SD network");
    strcpy(settings.secret.pass,"Mock SD password");
    settings.profiles=4;settings.secret.pairing[0]=99;settings.patch=1;
    settings.patch_ip[0]=192;settings.afo[0]=146;
    networks.selected=2;
    profile_capture(&networks.slots[2],&settings);
    profile_card=1;
    int before=writes;
    copy_from_card();assert(writes==before && !deleted);
    copy_requested=1;
    fail=writes+2;
    copy_from_card();assert(!deleted && !service_addr && profile_card);
    fail=0;
    copy_from_card();assert(deleted==1 && !service_addr && profile_card);
    before=writes;copy_from_card();assert(before==writes && deleted==2);
    profile_card=0;memset(&networks,0,sizeof networks);
    assert(profile_read(secret)==1 && networks.selected==2);
    sd_settings cfg={0};service_load(&cfg,secret);
    profile_apply(&cfg,&networks.slots[networks.selected]);
    assert(!strcmp(cfg.secret.pass,"Mock SD password") && cfg.secret.pairing[0]==99 &&
           cfg.profiles==4 && cfg.patch && cfg.patch_ip[0]==192);
    uint8_t buf[12316];
    assert(service_vpn(3,buf)==5678 && buf[5677]==7);
    puts("Explicit SD copy, failed copy, repeat without rewrite, and cardless cold boot verified");
}
static void put32(uint8_t *p,uint32_t x){memcpy(p,&x,4);}
static void packages(void){
    uint8_t b[BUNDLE_SIZE]={0},out[BUNDLE_SIZE],nonce[8]={1},tag[32];
    memset(flash,255,sizeof flash);
    flash[PACKAGE_BASE]=42; // unknown sector
    memcpy(b,"MWP1",4);put32(b+4,50000);put32(b+8,3704);put32(b+12,1);
    put32(b+132,3704-136);b[80]='A';package_id[0]=9;memcpy(b+16,package_id,32);
    tag_for(b,nonce,tag);
    assert(package_find(out)<0 && package_store(b,nonce,tag));
    assert(writes==1 && package_find(out)==1 && !memcmp(b,out,sizeof b));
    nonce[0]++;tag_for(b,nonce,tag);
    assert(package_store(b,nonce,tag) && writes==1);
    pairing[1]++;assert(package_find(out)<0 && !package_store(b,nonce,tag));pairing[1]--;
    put32(b+8,BUNDLE_SIZE);put32(b+132,BUNDLE_SIZE-136);
    memset(b+136,23,BUNDLE_SIZE-136);tag_for(b,nonce,tag);
    fail=writes+9;
    assert(!package_store(b,nonce,tag) && package_find(out)==1);
    fail=0;assert(package_store(b,nonce,tag));
    int at=package_find(out);
    assert(at>1 && !memcmp(b,out,BUNDLE_SIZE));
    flash[package_off(at)+105]^=1;assert(package_find(out)==1);
    for(unsigned i=0;i<65;i++){
        put32(package_id,100+i);memcpy(b+16,package_id,32);tag_for(b,nonce,tag);
        assert(package_store(b,nonce,tag) && package_find(out)>=0 && !memcmp(out,b,sizeof b));
    }
    assert(flash[PACKAGE_BASE]==42 && flash[PACKAGE_BASE-1]==255);
    puts("Package cache verified for identity, authentication, no-op, interrupted commit, corruption and ring wrap");
}
static void services(void){
    uint8_t key[32];sd_device_key(key);
    sd_settings c={0};
    char line[1024];
    strcpy(upload.pass,"23456789ABCDEF");
    int status=0;
    while(fgets(line,sizeof line,stdin)){
        line[strcspn(line,"\r\n")]=0;
        assert(!strncmp(line,"svc=",4));
        if(!status)assert(!upload_accept(line+4,"00000000"));
        status=upload_accept(line+4,"1234");
        assert(status);
    }
    assert(status==2 && !upload_commit());
    upload_reset();
    service_load(&c,key);
    assert(c.patch && c.ota && c.debug && c.profiles==4 && c.patch_ip[3]==20 &&
           c.debug_ip[3]==21 && c.secret.pairing[0]==65);
    uint8_t blob[12316];
    for(unsigned j=0;j<4;j++)assert(service_vpn(j,blob)==8000+(int)j && blob[0]==j+5);
    assert(!service_vpn(4,blob));
    c.debug_ip[3]=90;
    assert(!c.presence.enabled);
    c.presence.enabled=1;strcpy(c.presence.name,"Example");
    assert(service_edit(&c,key));memset(&c.presence,0,sizeof c.presence);service_load(&c,key);
    assert(c.presence.enabled && !strcmp(c.presence.name,"Example"));
    assert(c.debug_ip[3]==90 && c.profiles==4 && c.ota);
    for(unsigned i=0;i<4;i++)assert(service_vpn(i,blob)==8000+(int)i && blob[0]==i+5);
    for(unsigned j=SERVICE_BASE;j<PACKAGE_BASE-32;j++)
        assert(memcmp(flash+j,c.secret.pairing,32));
    service_config cfg={.format="M2WSVC01",.count=8,.afo={192,0,2,5},.pair={7}};
    uint8_t *data=malloc(SERVICE_LIMIT);memset(data,123,SERVICE_LIMIT);
    for(int i=0;i<8;i++)cfg.lengths[i]=12316;
    fail=writes+4;
    assert(!service_save(&cfg,data,SERVICE_LIMIT,key));fail=0;
    service_load(&c,key);assert(c.profiles==4);
    assert(service_save(&cfg,data,SERVICE_LIMIT,key));service_load(&c,key);
    assert(c.presence.enabled && c.profiles==8 && service_vpn(7,blob)==12316 && blob[12315]==123);
    int before=writes;
    assert(service_save(&cfg,data,SERVICE_LIMIT,key) && writes==before);
    flash[service_addr+512]^=1;
    service_load(&c,key);assert(c.profiles==4);
    key[0]++;memset(&c,0,sizeof c);service_load(&c,key);
    assert(!c.patch && !service_addr);
    free(data);
    puts("PC service transfer, device storage, wrong credentials, 8 VPN slots, interrupted writes and fallback verified");
}
int main(void){
    packages();services();migration();return 0;
}
