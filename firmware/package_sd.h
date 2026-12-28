// Pico2Maple SPI1 microSD. Core 0, one fresh mount per offline lookup.
#pragma once
#include "hardware/spi.h"
#include "ff.h"
#include "diskio.h"
#define CARD_CS 13
static int card_ready,card_blocks;
static uint32_t card_start;
static unsigned card_limit=1400;
static uint8_t card_io(uint8_t tx){
    uint8_t rx;
    spi_write_read_blocking(spi1,&tx,&rx,1);
    return rx;
}
static void card_release(void){
    gpio_put(CARD_CS,1);card_io(255);
}
static uint8_t card_command(unsigned cmd,uint32_t arg){
    card_release();
    gpio_put(CARD_CS,0);
    card_io(255);
    card_io(0x40|cmd);
    for(int i=24;i>=0;i-=8)card_io(arg>>i);
    card_io(cmd==0?0x95:cmd==8?0x87:1);
    for(int i=0;i<16;i++){
        uint8_t r=card_io(255);
        if(!(r&128))return r;
    }
    return 255;
}
DSTATUS disk_status(BYTE drive){
    return drive || !card_ready?STA_NOINIT:0;
}
DSTATUS disk_initialize(BYTE drive){
    if(drive)return STA_NOINIT;
    card_ready=0;
    gpio_init(CARD_CS);gpio_put(CARD_CS,1);gpio_set_dir(CARD_CS,GPIO_OUT);
    spi_init(spi1,300000);
    for(int i=10;i<=12;i++)gpio_set_function(i,GPIO_FUNC_SPI);
    gpio_pull_up(12);
    for(int i=0;i<12;i++)card_io(255);
    if(card_command(0,0)!=1 || card_command(8,0x1aa)!=1)goto done;
    card_io(255);card_io(255);
    if(card_io(255)!=1 || card_io(255)!=0xaa)goto done;
    for(;;){
        if(sys_now()-card_start>850 || card_command(55,0)>1)goto done;
        uint8_t r=card_command(41,0x40000000);
        if(!r)break;
        if(r!=1)goto done;
        sleep_ms(2);
    }
    if(card_command(58,0))goto done;
    card_blocks=card_io(255)&64;
    for(int i=0;i<3;i++)card_io(255);
    if(!card_blocks && card_command(16,512))goto done;
    spi_set_baudrate(spi1,8000000);
    card_ready=1;
done:
    card_release();
    return disk_status(drive);
}
DRESULT disk_read(BYTE drive,BYTE *dst,LBA_t lba,UINT count){
    if(disk_status(drive))return RES_NOTRDY;
    while(count--){
        if(sys_now()-card_start>card_limit || card_command(17,card_blocks?lba:lba*512))goto fail;
        uint32_t start=sys_now();
        uint8_t token;
        do{
            if(sys_now()-start>100)goto fail;
            token=card_io(255);
        }while(token==255);
        if(token!=0xfe)goto fail;
        spi_read_blocking(spi1,255,dst,512);
        card_io(255);card_io(255);card_release();
        lba++;dst+=512;
    }
    return RES_OK;
fail:
    card_release();card_ready=0;return RES_ERROR;
}
#ifdef M2W_SD_CONFIG
static int card_idle(void){
    uint32_t start=sys_now();
    do{
        if(card_io(255)==255)return 1;
    }while(sys_now()-start<500);
    return 0;
}
DRESULT disk_write(BYTE drive,const BYTE *src,LBA_t lba,UINT count){
    if(disk_status(drive))return RES_NOTRDY;
    while(count--){
        if(sys_now()-card_start>4500 || card_command(24,card_blocks?lba:lba*512))goto fail;
        card_io(255);card_io(0xfe);
        spi_write_blocking(spi1,src,512);
        card_io(255);card_io(255);
        if((card_io(255)&31)!=5 || !card_idle())goto fail;
        card_release();
        if(card_command(13,0) || card_io(255))goto fail;
        card_release();
        lba++;src+=512;
    }
    return RES_OK;
fail:
    card_release();card_ready=0;return RES_ERROR;
}
#endif
DRESULT disk_ioctl(BYTE drive,BYTE cmd,void *data){
    (void)data;
    if(disk_status(drive) || cmd!=CTRL_SYNC)return RES_PARERR;
#ifdef M2W_SD_CONFIG
    gpio_put(CARD_CS,0);int ok=card_idle();card_release();
    if(!ok)return RES_ERROR;
#endif
    return RES_OK;
}
static int sd_package(const uint8_t id[32],uint8_t *buf){
    static FATFS fs;
    static FIL file;
    char name[32];
    snprintf(name,sizeof name,"0:/M2W/%02X%02X%02X%02X.M2W",id[0],id[1],id[2],id[3]);
    int valid=0;
    card_start=sys_now();
    card_ready=0;
    if(f_mount(&fs,"0:",1)==FR_OK && f_open(&file,name,FA_READ)==FR_OK){
        UINT len=0;
        if(f_size(&file)>128 && f_size(&file)<=BUNDLE_SIZE){
            memset(buf,0,BUNDLE_SIZE);
            valid=f_read(&file,buf,f_size(&file),&len)==FR_OK && len==f_size(&file) &&
                  little(buf+8)==len && !memcmp(buf+16,id,32);
        }
        f_close(&file);
    }
    f_mount(NULL,"0:",0);
    return valid;
}
