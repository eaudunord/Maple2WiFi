// openMenu selects a game slot first. The standalone CD-R prompts for a swap.
#include <kos.h>
#include <dc/fs_iso9660.h>
static volatile struct {char tag[8];uint32_t retail;} launch={"M2WMODE1",0};
#define STAGE_STRING_(x) #x
#define STAGE_STRING(x) STAGE_STRING_(x)
#include <malloc.h>
#include <arch/cache.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "trial.h"
#include "stub.h"
#define IP_SIZE 32768u

static void line(unsigned row,const char *s){
    bfont_draw_str(vram_s+640*(48+row*32)+32,640,1,s);
}
static void show(const char *s){
    vid_clear(8,16,32);
    line(0,launch.retail?"Maple2WiFi / Retail / Loader " STAGE_STRING(M2W_STAGE_RELEASE):
                         "Maple2WiFi / openMenu / Loader " STAGE_STRING(M2W_STAGE_RELEASE));
    line(2,s);
}
static void stop(const char *s){
    show(s);line(4,"Reset to exit.");
    for(;;)thd_sleep(250);
}
static unsigned press_allowed(unsigned mask){
    int released=0;
    for(;;){
        thd_sleep(20);
        maple_device_t *d=maple_enum_dev(0,0);
        if(!d || !(d->info.functions&MAPLE_FUNC_CONTROLLER))continue;
        cont_state_t *s=maple_dev_status(d);
        if(!s)continue;
        unsigned b=s->buttons;
        if(!b)released=1;
        else if(released && (b&mask) && !(b&(b-1)))return b;
        else released=0;
    }
}
static unsigned press(void){return press_allowed(CONT_A|CONT_B|CONT_Y);}
static int save_report(const char *report,const char *filename){
    maple_device_t *d=maple_enum_dev(0,1);
    if(!d || !(d->info.functions&MAPLE_FUNC_MEMCARD))return -1;
    vmu_pkg_t pkg={0};
    strcpy(pkg.desc_short,"M2W test 01");
    strcpy(pkg.desc_long,filename);
    strcpy(pkg.app_id,"Maple2WiFi");
    pkg.icon_data=pkg.eyecatch_data=(const uint8_t*)"";
    pkg.data=(const uint8_t*)report;
    pkg.data_len=strlen(report);
    uint8_t *buf=NULL;
    int len=0;
    if(vmu_pkg_build(&pkg,&buf,&len)<0)return -1;
    int rc=len>512?-1:vmufs_write(d,filename,buf,len,0);
    free(buf);
    return rc;
}
#include "catalog_menu.h"
