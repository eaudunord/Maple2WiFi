// GP8 selector for one reviewed RP2350 image. Runs before core 1 and the network.
#pragma once
#include "stock_layout.h"
#define DUAL_MAGIC 0x3342574du
typedef struct {uint32_t magic,sequence,mode,check;} dual_record;
static int dual_valid(dual_record r){
    return r.magic==DUAL_MAGIC && r.mode<=2 && r.sequence &&
        r.check==~(r.sequence ^ r.mode ^ DUAL_MAGIC);
}
static int dual_latest(const dual_record r[2]){
    if(!dual_valid(r[0]))return dual_valid(r[1])?1:-1;
    return dual_valid(r[1]) && r[1].sequence>r[0].sequence?1:0;
}
static dual_record dual_next(const dual_record r[2],int current){
    unsigned seq=current<0?1:r[current].sequence+1;
    unsigned mode=current<0?1:r[current].mode^1;
    return (dual_record){DUAL_MAGIC,seq,mode,~(seq^mode^DUAL_MAGIC)};
}
#ifndef DUAL_TEST
#include "hardware/watchdog.h"
#include "stock_image.h"
_Static_assert(PICO_FLASH_SIZE_BYTES==0x400000u && PACKAGE_END==OTA_SECOND &&
    8192+OTA_LIMIT==0xb9000 && OTA_SECOND+OTA_LIMIT<=DUAL_PREF &&
    DUAL_PREF+8192<=DUAL_STOCK && DUAL_BYTES<=DUAL_WINDOW &&
    DUAL_STOCK+DUAL_WINDOW==0x3f0000,"dual flash layout");

// Only core 0 is running. Buffer and stack are in SRAM. Preserve the last
// good sector until the alternate record has been read back successfully.
static bool dual_save(unsigned slot,dual_record r){
    uint32_t off=DUAL_PREF+4096u*slot;
    uint8_t page[256];
    memset(page,255,sizeof page);
    memcpy(page,&r,sizeof r);
    uint32_t irq=save_and_disable_interrupts();
    flash_range_erase(off,4096);
    flash_range_program(off,page,sizeof page);
    restore_interrupts(irq);
    return !memcmp(cache_at(off),page,sizeof page);
}
// A failed ROM launch can reset address translation. Never return through
// remapped flash after that. Use ROM directly from SRAM to enter BOOTSEL.
static void __no_inline_not_in_flash_func(dual_launch)(rom_chain_image_fn chain,
        rom_reboot_fn reboot,uint8_t *work){
    chain(work,4096,XIP_BASE+DUAL_STOCK,DUAL_WINDOW);
    reboot(REBOOT2_FLAG_REBOOT_TYPE_BOOTSEL,10,0,0);
    for(;;)__asm volatile("nop");
}
#endif
static int dual_read(dual_record records[2]){
    for(unsigned i=0;i<2;i++)memcpy(&records[i],cache_at(DUAL_PREF+4096*i),sizeof(dual_record));
    return dual_latest(records);
}
static int dual_enabled(void){
    dual_record r[2];int i=dual_read(r);
    return i>=0 && r[i].mode!=2;
}
// Mode 2 disables switching. Enabling always starts with Maple2WiFi.
static int dual_configure(int enable){
    dual_record r[2];int i=dual_read(r);
    if(enable==(i>=0 && r[i].mode!=2))return 1;
    if(enable && !dual_stock_ok())return 0;
    unsigned seq=i<0?1:r[i].sequence+1,mode=enable?0:2;
    dual_record next={DUAL_MAGIC,seq,mode,~(seq^mode^DUAL_MAGIC)};
    if(!seq)return 0;
#ifdef DUAL_TEST
    return dual_save(i==0?1:0,next);
#else
    boot_info_t info;
    if(!ota_layout_ok(&info) || ota.trial || setup_busy())return 0;
    unsigned off=DUAL_PREF+(i==0?4096:0);
    uint8_t page[256];memset(page,255,sizeof page);memcpy(page,&next,sizeof next);
    return cache_write(off,NULL,4096) && cache_write(off,page,sizeof page) &&
        !memcmp(cache_at(off),page,sizeof page);
#endif
}
static bool dual_select(void){
    boot_info_t info;
    if(!ota_layout_ok(&info) || info.boot_type!=BOOT_TYPE_NORMAL ||
       watchdog_caused_reboot() ||
       (info.tbyb_and_update_info&BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING))return false;
    dual_record records[2];
    int current=dual_read(records);
    if(current<0 || records[current].mode==2)return false;
    // Require a continuous press at reset. A stuck button selects Maple2WiFi
    // for just this boot, without writing flash or passing a press to stock.
    busy_wait_ms(3);
    bool toggle=!gpio_get(SETUP_SWITCH_GPIO);
    if(toggle){
        for(int i=0;i<8;i++){
            busy_wait_ms(10);
            if(gpio_get(SETUP_SWITCH_GPIO)){toggle=false;break;}
        }
        if(toggle){
            int i=0;
            while(!gpio_get(SETUP_SWITCH_GPIO) && i++<500)busy_wait_ms(10);
            if(i>=500)return false;
            busy_wait_ms(30);
            if(!gpio_get(SETUP_SWITCH_GPIO))return false;
        }
    }
    bool stock=records[current].mode==1;
    if(toggle)stock=!stock;
    if(stock && !dual_stock_ok())return false;
    if(toggle && !dual_save(current==0?1:0,dual_next(records,current)))return false;
    return stock;
}
#ifndef DUAL_TEST
static void dual_boot(void){
    if(!dual_select())return;
    rom_chain_image_fn chain=(rom_chain_image_fn)rom_func_lookup_inline(ROM_FUNC_CHAIN_IMAGE);
    rom_reboot_fn reboot=(rom_reboot_fn)rom_func_lookup_inline(ROM_FUNC_REBOOT);
    if(!chain || !reboot)return;
    gpio_deinit(SETUP_SWITCH_GPIO);
    bootrom_release_lock(BOOTROM_LOCK_ENABLE);
    save_and_disable_interrupts();
    dual_launch(chain,reboot,ota.header);
}
#endif
