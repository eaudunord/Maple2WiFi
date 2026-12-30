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

#include "loader_ui.h"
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
static unsigned choose(unsigned selected){
    if(selected)draw_choices(selected);
    for(;;){
        unsigned key=press_allowed(CONT_A|CONT_START|CONT_DPAD_UP|CONT_DPAD_DOWN|
                                   CONT_DPAD_LEFT|CONT_DPAD_RIGHT);
        if(key==CONT_A || key==CONT_START)return selected;
        unsigned next=selected;
        if(key==CONT_DPAD_UP)next=0;
        if(key==CONT_DPAD_DOWN && !selected)next=choices[1]?1:choices[2]?2:0;
        if(key==CONT_DPAD_RIGHT && selected==1 && choices[2])next=2;
        if(key==CONT_DPAD_LEFT && selected==2 && choices[1])next=1;
        if(selected!=next)draw_choices(selected=next);
    }
}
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
