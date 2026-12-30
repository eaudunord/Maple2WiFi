// Host FatFs adapter. Run inside the temporary test directory.
#include "bulk.h"
#include "sources.h"
#include <unistd.h>
typedef unsigned UINT;
typedef int FRESULT;
typedef struct {unsigned fsize;} FILINFO;
#define FR_EXIST 8
#define FR_NO_FILE 4
#define FA_WRITE 2
#define FA_READ 1
#define FA_CREATE_ALWAYS 4
#define FA_OPEN_APPEND 8
static FILE *sd_file;
static uint8_t sd_text[1024];
static const char *file_name(const char *p){return strrchr(p,'/')+1;}
static int f_open(FILE **f,const char *path,int flags){
    *f=fopen(file_name(path),flags&FA_OPEN_APPEND?"ab":flags&FA_WRITE?"wb":"rb");
    return !*f;
}
static unsigned f_size(FILE **f){
    long start=ftell(*f);fseek(*f,0,SEEK_END);
    unsigned len=ftell(*f);fseek(*f,start,SEEK_SET);return len;
}
static int f_stat(const char *p,FILINFO *info){
    FILE *f;
    if(f_open(&f,p,FA_READ))return FR_NO_FILE;
    if(info)info->fsize=f_size(&f);
    return fclose(f);
}
#define f_unlink(p) (remove(file_name(p))?FR_NO_FILE:FR_OK)
#define f_close(f) fclose(*(f))
#define f_mkdir(p) FR_EXIST
#define f_rename(a,b) rename(file_name(a),file_name(b))
#define f_read(f,d,n,g) (*(g)=fread(d,1,n,*(f)),ferror(*(f)))
#define f_write(f,d,n,g) (*(g)=fwrite(d,1,n,*(f)),ferror(*(f)))
static int setup_busy(void){return 0;}
static int dual_enabled(void){return 0;}
static int dual_stock_ok(void){return 1;}
static int dual_configure(int on){return !on;}
static int sd_load(void){abort();}
static bulk_config link_bulk;
typedef struct {bulk_config bulk;unsigned automatic,github,first;} feed_record;
static feed_record feeds;
static int feed_save(feed_record next,const uint8_t *data){feeds=next;return 1;}
static int feed_hash(const void *p,size_t len,const uint8_t *digest){
    uint8_t h[32];
    return !mbedtls_sha256(p,len,h,0) && !memcmp(h,digest,32);
}
#include "settings_backup.h"
static int card_present=1,package_state,update_state;
enum {PKG_REQUEST=1,REQUESTED=2};
static struct {unsigned lost,fail;} dbg;
static struct {unsigned running;} updater;
#include "sd_log.h"
static void card_tests(void){
    char dir[]="/tmp/m2w-card-XXXXXX";
    char cwd[4096];
    assert(getcwd(cwd,sizeof cwd) && mkdtemp(dir) && !chdir(dir));
    source_defaults();sources.sd_log=1;sources.log_kb=4;
    link_bulk=(bulk_config){128,128,0};
    assert(backup_run(1) && backup_run(1));
    source_defaults();networks.selected=0;
    secret[0]^=1;int before=writes;assert(!backup_run(0) && writes==before);secret[0]^=1;
    assert(backup_run(0) && networks.selected==2 && sources.sd_log && bulk_limit(feeds.bulk)==512);
    FILE *f=fopen(file_name(BACKUP_FILE),"r+b");assert(f);
    fseek(f,-1,SEEK_END);fputc(88,f);fclose(f);
    before=writes;assert(!backup_run(0) && writes==before);
    for(unsigned i=0;i<10;i++)assert(sd_log_append(sd_text,1024));
    FILINFO info;assert(!f_stat(LOG_NOW,&info) && info.fsize==2048);
    assert(!f_stat(LOG_OLD,&info) && info.fsize==2048);
    f_unlink(LOG_NOW);f_unlink(LOG_OLD);f_unlink(BACKUP_FILE);
    assert(!chdir(cwd) && !rmdir(dir));
    puts("Card backup, wrong device, VPN corruption, settings restore and log rotation passed");
}
