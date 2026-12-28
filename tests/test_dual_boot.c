// Host simulation of the real power-on selector with two flash sectors.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define DUAL_TEST
#define BOOT_TYPE_NORMAL 0
#define BOOT_TBYB_AND_UPDATE_FLAG_BUY_PENDING 1
#define SETUP_SWITCH_GPIO 8
typedef struct {int boot_type,tbyb_and_update_info;} boot_info_t;
static int time_ms,release_at,writes,damaged,cut,trial,watchdog,bad_layout,special;
static unsigned char flash[8192];
static int ota_layout_ok(boot_info_t *b){
    *b=(boot_info_t){special,trial};
    return !bad_layout;
}
static int watchdog_caused_reboot(void){return watchdog;}
static void busy_wait_ms(int n){time_ms+=n;}
static int gpio_get(unsigned pin){assert(pin==8);return time_ms>=release_at;}
static bool dual_stock_ok(void){return !damaged;}
static const unsigned char *cache_at(unsigned address){
    assert(address==0x338000 || address==0x339000);
    return flash+address-0x338000;
}
static bool save_record(unsigned,const void *);
#define dual_save(slot,r) save_record(slot,&(dual_record[]){r}[0])
#include "dual_boot.h"
static bool save_record(unsigned slot,const void *record){
    dual_record r=*(const dual_record*)record;
    assert(slot<=1);
    writes++;
    memset(flash+4096*slot,255,4096);
    memcpy(flash+4096*slot,&r,cut?8:sizeof r);
    return !cut;
}
static int boot(int hold){
    time_ms=0;
    release_at=hold;
    return dual_select();
}
int main(void){
    memset(flash,255,sizeof flash);
    assert(!boot(0) && !boot(40) && !boot(6000) && !writes);
    assert(!boot(500) && !dual_enabled() && !writes);
    damaged=1;assert(!dual_configure(1));damaged=0;
    assert(dual_configure(1) && dual_enabled() && !boot(0));
    writes=0;
    assert(boot(500) && boot(0) && boot(0) && writes==1);
    assert(!boot(6000) && boot(0) && writes==1);
    damaged=1;assert(!boot(0));damaged=0;
    trial=1;assert(!boot(500));trial=0;
    watchdog=1;assert(!boot(500));watchdog=0;
    bad_layout=1;assert(!boot(500));bad_layout=0;
    special=1;assert(!boot(500));special=0;
    assert(writes==1);
    cut=1;assert(!boot(500));cut=0;
    assert(boot(0));
    assert(!boot(500) && !boot(0) && writes==3);
    damaged=1;assert(!boot(500) && writes==3);damaged=0;
    for(int i=0;i<100;i++){
        assert(boot(200)==!(i%2));
        assert(boot(0)==!(i%2));
    }
    assert(writes==103);
    assert(boot(500));
    assert(dual_configure(0) && !dual_enabled() && !boot(500) && !boot(0));
    assert(dual_configure(1) && !boot(0));
}
