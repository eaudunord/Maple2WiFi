#pragma once
enum { WEB_FACTORY=20, WEB_PAIR_APPLY };
static unsigned probe_start;
static unsigned source_action(web_fields *f,char *out,size_t cap){
    const char *cmd=f->action+3;
#define ANSWER(msg) do{snprintf(out,cap,"%s",msg);return 0;}while(0)
    if(!strcmp(cmd,"state")){
        if(local_probe==1)ANSWER("Checking local server");
        if(local_probe==2){
            snprintf(out,cap,"Local firmware ready %02x%02x%02x%02x%02x%02x",
                local_hash[0],local_hash[1],local_hash[2],local_hash[3],local_hash[4],local_hash[5]);
            return 0;
        }
        if(gh.job || !feed_offer)ANSWER(feed_status);
        feed_entry *e=&feeds.seen;
        snprintf(out,cap,"GitHub generation %u. Running build %u. Firmware %u%s. Outtrigger %u%s. %s",
            e->generation,feeds.installed,e->fw,e->rollback?" rollback":e->fw==feeds.installed?" current":"",
            e->patch,e->undo?" rollback":feeds.length && !memcmp(feeds.sha,e->digest,32)?" installed":"",
            feed_status);
        return 0;
    }
    if(gh.job || ota.size || ota.trial || ota.waiting || local_probe==1 || stock || setup_busy())
        ANSWER("Adapter busy");
    if(!strcmp(cmd,"reset") && !strcmp(f->ssid,"RESET")){
        if(card_present)ANSWER("Remove the SD card and reboot before resetting flash.");
        snprintf(out,cap,"Resetting Pico settings. Keep power connected.");return WEB_FACTORY;
    }
    if(web->mode!=WEB_LAN)ANSWER("Open setup on the home network.");
    if(!strcmp(cmd,"local")){
        if(!ota.enabled || !patch_enabled || !repository_paired)ANSWER("Save the paired server first.");
        local_probe=1;feed_offer=0;probe_start=sys_now();ota.check_at=probe_start;
        feed_status="No queued local update";ANSWER("Checking local server");
    }
    if(!strcmp(cmd,"paired") && local_probe==2){
        snprintf(out,cap,"Starting paired update. Watch the OLED.");return WEB_PAIR_APPLY;
    }
    if(!feeds.github)ANSWER("Enable GitHub and save first.");
    if(!strcmp(cmd,"check")){
        local_probe=0;feed_begin(FEED_CHECK,false);ANSWER(feed_status);
    }
    if(!feed_offer)ANSWER("Check GitHub first.");
    if(!strcmp(cmd,"patch")){
        feed_begin(FEED_PATCH,false);ANSWER(feed_status);
    }
    if(!strcmp(cmd,"install")){
        if(!ota.enabled || ota_busy())ANSWER("Firmware update unavailable while busy");
        if(feeds.installed==feeds.seen.fw)ANSWER("Already current");
        feed_begin(FEED_FW,false);ANSWER(feed_status);
    }
    ANSWER("Check the selected source first.");
#undef ANSWER
}
static int feed_reset(void){
    // No SD writes, device key erasure, application erase or vendor image erase.
    if(card_present || setup_busy() || !cache_victim_ready || !dual_configure(0))return 0;
    for(unsigned i=0;i<2;i++){
        unsigned bank=SERVICE_BASE+i*SERVICE_SLOT;
        if(!memcmp(cache_at(bank),"M2W-BNK1",8)){
            for(unsigned j=SERVICE_SLOT;j;j-=4096)
                if(!cache_write(bank+j-4096,NULL,4096))return 0;
        }
        unsigned off=NET_BASE+i*4096;
        if(!memcmp(cache_at(off),"M2W-NET1",8) && !cache_write(off,NULL,4096))return 0;
        off=FEED_BASE+i*FEED_SLOT;
        if(feed_owned(off)){
            for(unsigned j=FEED_SLOT;j;j-=4096)
                if(!cache_write(off+j-4096,NULL,4096))return 0;
        }
        off=CACHE_BASE+i*CACHE_SLOT;
        if(!memcmp(cache_at(off),cache_magic,16)){
            for(unsigned j=CACHE_SLOT;j;j-=4096)
                if(!cache_write(off+j-4096,NULL,4096))return 0;
        }
    }
    for(unsigned i=0;i<PACKAGE_SECTORS;i++){
        unsigned off=package_off(i);
        if((!memcmp(cache_at(off),"M2W-PKG1",8) || !memcmp(cache_at(off),"M2W-DNT1",8))
            && !cache_write(off,NULL,4096))return 0;
    }
    return 1;
}
