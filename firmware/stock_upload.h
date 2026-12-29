#pragma once
// The browser supplies only sequential RP2350 payload bytes. Never accept
// physical addresses. Hash the relocated image against the boot selector.
#define STOCK_COUNT ((DUAL_BYTES+4095u)/4096u)
_Static_assert(STOCK_COUNT==168 && DUAL_BYTES%256==0 &&
    DUAL_STOCK%4096==0 && STOCK_COUNT*4096<=DUAL_WINDOW,"review stock release");
typedef struct {
    mbedtls_sha256_context sha;
    uint8_t hashes[STOCK_COUNT][32];
    unsigned next;
} stock_transfer;
static stock_transfer *stock;
static void stock_clear(void){
    if(stock){
        mbedtls_sha256_free(&stock->sha);
        free(stock);
        stock=NULL;
    }
}
static int stock_ready(void){
    boot_info_t info;
#ifdef M2W_FEEDS
    if(gh.job || local_probe)return 0;
#endif
    return !setup_busy() && cache_victim_ready && !ota.trial && !ota.waiting &&
        !ota.size && ota_layout_ok(&info) &&
        !(info.tbyb_and_update_info & BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING);
}
static int stock_relocate(unsigned i,uint8_t *p){
    static const uint32_t offset[]={0xa526c,0xa52ac};
    static const uint32_t original[]={0x100b9000,0x103fc000};
    for(unsigned j=0;j<2;j++){
        if(offset[j]/4096!=i)continue;
        uint32_t ptr;
        memcpy(&ptr,p+offset[j]%4096,4);
        if(ptr!=original[j])return 0;
        ptr+=0x0c000000;
        memcpy(p+offset[j]%4096,&ptr,4);
    }
    return 1;
}
// Each request carries the session token, big-endian step, then one sector.
// Verify in order. Write sectors 1..167 before 0. Skip identical sectors.
static const char *stock_step(unsigned step,uint8_t *p,unsigned n){
    if(!stock_ready())return "BUSY";
    if(!step){
        stock_clear();
        stock=calloc(1,sizeof *stock);
        if(!stock)return "MEMORY";
        mbedtls_sha256_init(&stock->sha);
        if(mbedtls_sha256_starts(&stock->sha,0))return "ERROR";
    }
    if(!stock || step!=stock->next || step>=2*STOCK_COUNT)return "ORDER";
    int write=step>=STOCK_COUNT;
    unsigned i=write?(step+1)%STOCK_COUNT:step;
    unsigned size=i+1==STOCK_COUNT?DUAL_BYTES-4096*i:4096;
    if(n!=size || !stock_relocate(i,p))return "UNSUPPORTED";
    uint8_t hash[32];
    mbedtls_sha256_context block;
    mbedtls_sha256_init(&block);
    int ok=!mbedtls_sha256_starts(&block,0) && !mbedtls_sha256_update(&block,p,n)
        && !mbedtls_sha256_finish(&block,hash);
    mbedtls_sha256_free(&block);
    if(!ok)return "ERROR";
    if(!write){
        memcpy(stock->hashes[i],hash,32);
        if(mbedtls_sha256_update(&stock->sha,p,n))return "ERROR";
        if(++stock->next==STOCK_COUNT){
            if(mbedtls_sha256_finish(&stock->sha,hash) || memcmp(hash,dual_expected,32))
                return "UNSUPPORTED";
            return dual_stock_ok()?"CURRENT":"VERIFIED";
        }
    }else{
        if(memcmp(hash,stock->hashes[i],32))return "CHANGED";
        unsigned off=DUAL_STOCK+i*4096;
        if(memcmp(cache_at(off),p,n)){
            if(setup_busy() || !cache_write(off,NULL,4096) || setup_busy() ||
                !cache_write(off,p,n) || memcmp(cache_at(off),p,n))return "FLASH";
        }
        if(++stock->next==2*STOCK_COUNT)return dual_stock_ok()?"DONE":"FLASH";
    }
    return "NEXT";
}
static const char *stock_receive(uint8_t *body,unsigned n,const char *pin,unsigned *failures){
    if(n<34 || strlen(pin)!=32 || memcmp(body,pin,32)){
        ++*failures;
        return "PIN";
    }
    const char *status=stock_step(body[32]*256u+body[33],body+34,n-34);
    if(strcmp(status,"NEXT") && strcmp(status,"VERIFIED"))stock_clear();
    return status;
}
