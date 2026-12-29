// Host test. Input is the reviewed, unmodified RP2350 payload from the UF2.
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/sha256.h"
#include "stock_layout.h"
#ifndef M2W_DUAL_BOOT
#define M2W_DUAL_BOOT
#endif
#include "setup_form.h"
#define BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING 1
typedef struct {unsigned tbyb_and_update_info;} boot_info_t;
static int setup_busy(void);
static int loader_seen,cache_victim_ready=1,layout=1,fail,writes;
static struct {int trial,waiting,size;} ota;
static int ota_layout_ok(boot_info_t *boot){boot->tbyb_and_update_info=0;return layout;}
static uint8_t flash[4194304],image[DUAL_BYTES];
static const uint8_t *cache_at(unsigned off){return flash+off;}
static int cache_write(unsigned off,const uint8_t *p,unsigned n){
    assert(off>=DUAL_STOCK && off+n<=DUAL_STOCK+DUAL_WINDOW);
    assert(!(off%4096) && !(n%256));
    if(p){
        if(fail)return 0;
        memcpy(flash+off,p,n);
    }else{
        assert(n==4096);
        memset(flash+off,255,n);
    }
    writes++;
    return 1;
}
#include "stock_image.h"
static int setup_busy(void){return loader_seen;}
#include "stock_upload.h"
static unsigned failures;
static const char *send_step(unsigned step,int corrupt){
    unsigned index=step<STOCK_COUNT?step:(step+1)%STOCK_COUNT;
    unsigned n=index==STOCK_COUNT-1?DUAL_BYTES-index*4096:4096;
    char data[6145],*body;
    int len=sprintf(data,"POST /stock HTTP/1.1\r\nHost: 192.0.2.1\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\n\r\n",34+n);
    memcpy(data+len,"12345678123456781234567812345678",32);data[len+32]=step>>8;data[len+33]=step;
    memcpy(data+len+34,image+index*4096,n);
    if(corrupt)data[len+34]^=1;
    assert(web_request(data,len+33+n,"192.0.2.1",&body)==0);
    data[len+33+n]=image[index*4096+n-1];
    assert(web_request(data,len+34+n,"192.0.2.1",&body)==4);
    return stock_receive((uint8_t*)body,n+34,"12345678123456781234567812345678",&failures);
}
static void verify(const char *want){
    for(unsigned i=0;i<STOCK_COUNT;i++)
        assert(!strcmp(send_step(i,0),i+1==STOCK_COUNT?want:"NEXT"));
}
int main(int argc,char **argv){
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");
    assert(f && fread(image,1,sizeof image,f)==sizeof image && fgetc(f)==EOF);
    fclose(f);
    char req[]="GET /app.js HTTP/1.1\r\nHost: 192.0.2.1\r\n\r\n",*body;
    assert(web_request(req,strlen(req),"192.0.2.1",&body)==5);
    assert(web_request(req,strlen(req),"192.0.2.2",&body)==-1);
    memset(flash,0x55,sizeof flash);
    assert(!strcmp(stock_receive((uint8_t*)"0000000000",10,"12345678123456781234567812345678",&failures),"PIN") && failures==1);
    assert(!strcmp(send_step(3,0),"ORDER"));
    layout=0;assert(!strcmp(send_step(0,0),"BUSY"));layout=1;
    ota.trial=1;assert(!strcmp(send_step(0,0),"BUSY"));ota.trial=0;
    image[16]^=1;verify("UNSUPPORTED");image[16]^=1;
    verify("VERIFIED");
    assert(!strcmp(send_step(STOCK_COUNT,1),"CHANGED"));
    assert(!writes);
    verify("VERIFIED");
    loader_seen=1;assert(!strcmp(send_step(STOCK_COUNT,0),"BUSY"));loader_seen=0;
    assert(!writes);
    verify("VERIFIED");
    fail=1;assert(!strcmp(send_step(STOCK_COUNT,0),"FLASH"));fail=0;
    assert(!dual_stock_ok() && !stock);
    verify("VERIFIED");
    for(unsigned i=STOCK_COUNT;i<2*STOCK_COUNT;i++)
        assert(!strcmp(send_step(i,0),i+1==2*STOCK_COUNT?"DONE":"NEXT"));
    assert(dual_stock_ok() && !stock);
    int old=writes;verify("CURRENT");assert(writes==old && !stock);
    for(unsigned i=0;i<sizeof flash;i++)
        if(i<DUAL_STOCK || i>=DUAL_STOCK+4096*STOCK_COUNT)assert(flash[i]==0x55);
    puts("Stock upload and flash isolation passed");
}
