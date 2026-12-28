// Standalone compatibility disc, separate from the automatic openMenu loader.
#include <kos.h>
#include <malloc.h>
#include <arch/cache.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "trial.h"
#ifdef M2W_STREAM
#include "stub.h"
#else
extern uint8_t transfer[],transfer_end[];
extern uint32_t source,words;
#endif
#define IP_SIZE 32768u

static void line(unsigned row,const char *s){
    bfont_draw_str(vram_s+640*(48+row*32)+32,640,1,s);
}
static void show(const char *s){
    vid_clear(8,16,32);
#if defined(M2W_CATALOG) && defined(M2W_MOUNTED) && defined(M2W_DIAGNOSTIC)
    line(0,"Maple2WiFi / Packages 03 / WinCE");
#elif defined(M2W_CATALOG) && defined(M2W_MOUNTED)
    line(0,"Maple2WiFi / Catalog 01 / Mount 02");
#elif defined(M2W_CATALOG)
    line(0,"Maple2WiFi / Patch catalog 01");
#elif defined(M2W_CHUCHU)
    line(0,"Maple2WiFi / ChuChu + DreamKey 01");
#elif defined(M2W_STREAM)
    line(0,"Maple2WiFi / Pico stream 01");
#else
    line(0,"Maple2WiFi / Compatibility test 01");
#endif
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
#ifdef M2W_CATALOG
#include "catalog_menu.h"
#else
int main(void){
    vid_set_mode(DM_640x480,PM_RGB565);
    show("Select the stock game with the drive button.");
    int state=0,type=0;
    while(cdrom_get_status(&state,&type)!=ERR_OK || type!=CD_GDROM ||
          (state!=CD_STATUS_PAUSED && state!=CD_STATUS_STANDBY) || cdrom_reinit()!=ERR_OK)
        thd_sleep(250);
    show("Scanning stock executable...");
    uint8_t *ip=memalign(32,IP_SIZE);
    if(!ip || cdrom_read_sectors(ip,45150,16)!=ERR_OK || !valid_disc(ip))
        stop("Expected a GD-ROM with 1ST_READ.BIN.");
    file_t fd=fs_open("/cd/1ST_READ.BIN",O_RDONLY);
    if(fd<0)stop("Cannot open boot executable.");
    size_t n=fs_total(fd);
    if(n<SLOT || n>LIMIT)stop("Unsupported boot executable size.");
    unsigned total=(IP_SIZE+n+31)&~31u;
    uint8_t *image=memalign(32,total);
    if(!image || (uintptr_t)image<0x8c010000 || (uintptr_t)image+total>0x8cf00000)
        stop("Not enough staging memory.");
    memcpy(image,ip,IP_SIZE);
    free(ip);
    uint8_t *x=image+IP_SIZE;
    memset(x+n,0,total-IP_SIZE-n);
    for(unsigned pos=0;pos<n;){
        ssize_t got=fs_read(fd,x+pos,n-pos);
        if(got<=0 || (size_t)got>n-pos)stop("Disc read failed.");
        pos+=got;
    }
    fs_close(fd);
    Plan p;
    enum verdict v=inspect(image,x,n,&p);
    const char *labels[]={"Invalid disc","Known product mismatch","No unique complete match",
                          "Listed match","Unlisted experimental match"};
    char title[48],summary[48],sites[48],filename[13],report[320];
    unsigned hash=crc(x,n);
    snprintf(title,sizeof title,"%.16s   CRC %08X",(char*)image+64,hash);
    snprintf(summary,sizeof summary,"DTE %06X  Maple %06X  Timer %08X",p.table,p.finalizer,p.timer);
    snprintf(sites,sizeof sites,"Probe %06X  ID %06X  Slot %06X",p.probe,p.country,p.block);
    snprintf(filename,sizeof filename,"M2W-%08X",hash);
    snprintf(report,sizeof report,"M2W test 01 / Katana 01 / pre-launch\n%s\n%u bytes\n%s\n%s\n%s\nContext %08X Model %06X Base %08X\n",
             title,(unsigned)n,labels[v],summary,sites,p.context,p.model,p.base);
#ifdef M2W_CHUCHU
    if(n!=0x176160 || hash!=0x83e2ca42 || crc(image,IP_SIZE)!=0xd5e11389 ||
       memcmp(image+64,"MK-51049  V1.007",16) || v!=TRIAL)
        stop("Use stock ChuChu US v1.007.");
#endif
    show(title);line(3,labels[v]);line(4,summary);line(5,sites);
    int ready=v==LISTED || v==TRIAL;
    if(ready)line(6,p.probe?"Katana / helper ID":"Katana / direct ID");
    line(7,"Y save scan to VMU A1   B stop");
    line(8,ready?"A install in RAM and launch (experimental)":"Launch blocked. Zero means no match.");
    for(;;){
        unsigned key=press();
        if(key==CONT_B)stop("Stopped. No game changes.");
        if(key==CONT_A && ready)break;
        if(key==CONT_Y){
            line(9,"Saving scan. Keep VMU connected.");
            line(10,save_report(report,filename)?"Not saved. Check VMU or existing file.":"Saved one block to VMU A1.");
            line(11,filename);
            do{key=press();}while(key==CONT_Y || (key==CONT_A && !ready));
            if(key==CONT_B)stop("Stopped. No game changes.");
            break;
        }
    }
    show("Checking again before installation...");
#ifdef M2W_STREAM
    _Static_assert(OFFSET_plan+sizeof(Plan)<=sizeof(stub),"Invalid parameter offset");
    if(!ready || inspect(image,x,n,&p)!=v || crc(x,n)!=hash)stop("Verification failed.");
    wr(stub+OFFSET_source,(uintptr_t)image|0x20000000u);
    wr(stub+OFFSET_words,total/4);
    memcpy(stub+OFFSET_plan,&p,sizeof(p));
    show("Fetching driver from Pico on D...");
    dcache_flush_range((uintptr_t)image,total);
    arch_exec_at(stub,sizeof(stub)&~3u,0xacf00000);
#else
    if(!launch_trial(image,x,n,1))stop("Verification failed.");
    source=(uintptr_t)image|0x20000000u;
    words=total/4;
    dcache_flush_range((uintptr_t)image,total);
    arch_exec_at(transfer,transfer_end-transfer,0xacf00000);
#endif
    return 0;
}
#endif
