#pragma once
// FatFs is shared with the loader. Flush one batch at a time on core 0,
// never inside a lwIP callback or while a patch read is in progress.
#define LOG_NOW "0:/M2W/DEBUG.LOG"
#define LOG_OLD "0:/M2W/DEBUG.OLD"
static int sd_log_append(const void *p,unsigned n){
    unsigned half=sources.log_kb*512u;
    FRESULT rc=f_mkdir("0:/M2W");
    if(rc!=FR_OK && rc!=FR_EXIST)return 0;
    FILINFO info;
    if(f_stat(LOG_OLD,&info)==FR_OK && info.fsize>half && f_unlink(LOG_OLD)!=FR_OK)return 0;
    if(f_stat(LOG_NOW,&info)==FR_OK && info.fsize+n>half){
        if(info.fsize>half){
            if(f_unlink(LOG_NOW)!=FR_OK)return 0;
        }else{
            rc=f_unlink(LOG_OLD);
            if((rc!=FR_OK && rc!=FR_NO_FILE) || f_rename(LOG_NOW,LOG_OLD)!=FR_OK)return 0;
        }
    }
    if(f_open(&sd_file,LOG_NOW,FA_WRITE|FA_OPEN_APPEND)!=FR_OK)return 0;
    UINT written=0;
    int ok=f_write(&sd_file,p,n,&written)==FR_OK && written==n;
    return f_close(&sd_file)==FR_OK && ok;
}
static void sd_log_write(const char *p,unsigned n){
    static char buf[4096];
    static unsigned used_bytes,last,failed_at;
    unsigned now=sys_now();
    if(!card_present || !sources.sd_log || (failed_at && now-failed_at<30000))return;
    unsigned max=sources.log_kb<8?sources.log_kb*512u:sizeof buf;
    if(n>max)return;
    if(used_bytes && (used_bytes+n>max || now-last>=2000)){
        if(updater.running || package_state==PKG_REQUEST || update_state==REQUESTED){
            dbg.lost++;return;
        }
        int ok=sd_mount() && sd_log_append(buf,used_bytes);
        sd_unmount();last=now;used_bytes=0;
        if(!ok){dbg.fail++;failed_at=now;return;}
        failed_at=0;
    }
    memcpy(buf+used_bytes,p,n);used_bytes+=n;
}