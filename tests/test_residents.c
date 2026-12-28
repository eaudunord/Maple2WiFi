// Exercise the production Maple endpoints and dual-slot cache on fake flash.
// Build with the same catalog.h as the firmware and link libcrypto and zlib.
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <openssl/hmac.h>
#include <zlib.h>
#include "catalog_bus.h"
#define CACHE_TEST
static unsigned char flash[2*36864],key[32];
static unsigned writes,fail_at;
static int cache_fits(void){return 1;}
static const uint8_t *cache_at(unsigned off){return flash+(off-0x200000);}
static int cache_write(unsigned off,const uint8_t *data,unsigned n){
    if(++writes==fail_at)return 0;
    assert(off>=0x200000 && off+n<=0x200000+sizeof flash);
    uint8_t *p=(uint8_t*)cache_at(off);
    if(data)memcpy(p,data,n);else memset(p,255,n);
    return 1;
}
static int authenticate(const uint8_t *data,const uint8_t *nonce,const uint8_t *tag){
    uint8_t buf[8+BUNDLE_SIZE],digest[32];
    memcpy(buf,nonce,8);memcpy(buf+8,data,BUNDLE_SIZE);
    HMAC(EVP_sha256(),key,32,buf,sizeof buf,digest,NULL);
    return !memcmp(tag,digest,32) && little(data+4)==CATALOG_ABI;
}
#include "resident_cache.h"
#define IP_SIZE 32768
static unsigned catalog_ticket,response[52],fault;
static uint8_t catalog[1536];
static unsigned rd(const uint8_t *p){return little(p);}
static void wr(uint8_t *p,unsigned v){memcpy(p,&v,4);}
static unsigned crc(const uint8_t *p,unsigned n){return crc32(0,p,n);}
static int command(unsigned op,unsigned token){
    uint8_t q[16]={3,192,224,128,'U','P','0','1'};
    wr(q+8,__builtin_bswap32(op));wr(q+12,__builtin_bswap32(token));
    const uint8_t *r=catalog_reply(q,sizeof q);
    if(!r)return 0;
    for(unsigned i=0;i<52;i++)response[i]=wire32(r+4*i);
    if(fault==op)response[4]^=1;
    return response[2]==token && response[3]>>8==op;
}
#include "resident_pull.h"
static void restart(void){
    current=cached_bundle=ticket=result=update_state=0;saved_slot=-1;
    memset(banks,0,sizeof banks);
    cache_restore();
}
static void exercise(unsigned status){
    assert(command(0,++catalog_ticket));
    update_state=status==1?VERIFIED:REJECTED;
    assert(command(0,catalog_ticket) && response[3]==status);
    for(unsigned page=1;page<=8;page++){
        assert(command(page,catalog_ticket));
        for(unsigned j=0;j<48;j++)
            wr(catalog+192*(page-1)+4*j,__builtin_bswap32(response[4+j]));
    }
    assert(!command(11,catalog_ticket+1) && !command(134,catalog_ticket));
    const uint8_t *dir=banks[current]+RES_BASE;
    assert(rd(dir+4)>0);
    for(unsigned i=0;i<rd(dir+4);i++){
        const uint8_t *p=dir+16+i*64,*rows[3]={0};
        uint8_t image[IP_SIZE+64]={0};
        wr(image+IP_SIZE+44,rd(p+12));
        assert(!resident_choices(rows,rd(p)^1,rd(p+4),rd(p+8),rd(p+12),status));
        assert(resident_choices(rows,rd(p),rd(p+4),rd(p+8),rd(p+12),status)>0);
        const uint8_t *row=rows[rd(p+32)-1];
        assert(row && !memcmp(p,row,64));
        image[0x4400]=1;
        assert(!resident_install(image,row,status));image[0x4400]=0;
        fault=11+(rd(p+28)-RES_BASE+191)/192;
        assert(!resident_install(image,row,status) && rd(image+IP_SIZE+44)==rd(p+12));
        fault=0;memset(image+0x4400,0,5120);
        assert(resident_install(image,row,status));
        assert(!memcmp(image+0x4400,banks[current]+rd(p+28),rd(p+24)));
        assert(rd(image+IP_SIZE+44)==rd(p+16));
        if(status==1){
            char name[64];snprintf(name,sizeof name,"received-%u.bin",i);
            FILE *f=fopen(name,"wb");assert(f);
            assert(fwrite(image+0x4400,1,rd(p+24),f)==rd(p+24));fclose(f);
        }
    }
}
int main(void){
    uint8_t a[BUNDLE_SIZE],b[BUNDLE_SIZE],nonce[8],ta[32],tb[32];
    assert(fread(key,1,32,stdin)==32 && fread(nonce,1,8,stdin)==8);
    assert(fread(a,1,sizeof a,stdin)==sizeof a && fread(ta,1,32,stdin)==32);
    assert(fread(b,1,sizeof b,stdin)==sizeof b && fread(tb,1,32,stdin)==32);
    memset(flash,255,sizeof flash);restart();assert(!cached_bundle);
    assert(cache_store(a,nonce,ta));unsigned steps=writes;
    assert(cache_store(a,nonce,ta) && steps==writes);
    memcpy(banks[1],a,sizeof a);exercise(1);
    restart();exercise(2);
    for(unsigned i=1;i<=steps;i++){
        fail_at=writes+i;
        assert(!cache_store(b,nonce,tb));
        restart();assert(cached_bundle && !memcmp(banks[current],a,sizeof a));
    }
    assert(cache_store(b,nonce,tb));restart();
    assert(!memcmp(banks[current],b,sizeof b));
    flash[CACHE_SLOT+4200]^=1;restart();
    assert(!memcmp(banks[current],a,sizeof a));
    key[0]^=1;restart();assert(!cached_bundle);
    printf("All resident options, CRC rejection, offline boot, %u interrupted writes, key change and corruption passed\n",steps);
}
