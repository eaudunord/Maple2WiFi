#pragma once
enum { WEB_FACTORY=20, WEB_PAIR_APPLY, WEB_RESTORE, WEB_IMPORT };
static int ld_import(void){
    int ok=0;
    if(sd_mount() && f_open(&sd_file,"0:/M2W/LOADER.BIN",FA_READ)==FR_OK){
        uint8_t buf[1024];UINT got;
        ok=f_read(&sd_file,&ld_offer,sizeof ld_offer,&got)==FR_OK && got==sizeof ld_offer &&
           f_size(&sd_file)>=sizeof ld_offer+ld_offer.packed;
        if(ok){
            unsigned extra=f_size(&sd_file)-sizeof ld_offer-ld_offer.packed;
            ok=extra<=sizeof(release_rules) && (!extra || (f_read(&sd_file,buf,extra,&got)==FR_OK && got==extra)) &&
               ld_policy(buf,extra,NULL) && ld_prepare();
        }
        while(ok && ld_seen<ld_offer.packed){
            unsigned n=ld_offer.packed-ld_seen;
            if(n>sizeof buf)n=sizeof buf;
            card_start=sys_now();
            ok=!setup_busy() && f_read(&sd_file,buf,n,&got)==FR_OK && got==n && ld_append(buf,n);
        }
        ok=f_close(&sd_file)==FR_OK && ok && !setup_busy() && ld_commit();
    }
    sd_unmount();return ok;
}
static unsigned probe_start;
static unsigned source_action(web_fields *f,char *out,size_t cap){
    const char *cmd=f->action+3;
#define ANSWER(msg) do{snprintf(out,cap,"%s",msg);return 0;}while(0)
    if(gh.committed){
        if(!strcmp(cmd,"ack")){web->notice_ack=1;ANSWER("Restarting");}
        if(strcmp(cmd,"state"))ANSWER("Restart pending.");
        int fw=gh.job==FEED_FW;
        snprintf(out,cap,"VERIFIED %u %u",fw?fw_target.fw:0,
                 fw?(feed_paired(&fw_target)?fw_target.recommended_loader:0):ld_offer.release);
        return 0;
    }
    if(web->sd_install)ANSWER("Checking signed SD loader");
    if(!strcmp(cmd,"scan")){
        if(gh.job || stock)ANSWER("Wait for the current operation.");
        if(survey.state==2 && cyw43_wifi_scan_active(&cyw43_state))ANSWER("Scanning");
        memset(&survey,0,sizeof survey);survey.state=1;survey.started=sys_now();
        ANSWER("Scanning");
    }
    if(!strcmp(cmd,"networks")){survey_view(out,cap);return 0;}
    if(!strcmp(cmd,"backstat")){
        if(web->backup==1)ANSWER("Writing SD backup");
        if(web->backup==2)ANSWER("Saved M2W/SETTINGS.BIN. Restore on this Pico only.");
        ANSWER("Backup failed. Save settings first and check the SD card.");
    }
    if(!strcmp(cmd,"read")){
        if(gh.job==SOURCE_INFO)ANSWER("Checking source");
        if(discovery[0]){snprintf(out,cap,"SOURCE %s",discovery);return 0;}
        ANSWER(feed_status);
    }
    if(!strcmp(cmd,"state")){
        if(gh.job==FEED_FW && gh.headers && fw_target.size){
            snprintf(out,cap,"Downloading firmware %u%% (%u/%u bytes). Keep power connected.",
                gh.used*100/fw_target.size,gh.used,fw_target.size);return 0;
        }
        if(gh.job==LD_INSTALL){
            snprintf(out,cap,"Downloading game loader (%u/%u bytes)",ld_seen,ld_offer.packed);
            return 0;
        }
        if(gh.job)ANSWER(feed_status);
        if(ld_ready){
            char id[33];publisher_text(id,&offer_ld);
            snprintf(out,cap,"LD %u %u %u 0 %u %s",ld_offer.release,ld_offer.min_fw,ld_offer.rollback,!same_owner(&offer_ld,&installed.loader),id);return 0;
        }
        if(feed_offer){
            if(!feed_fw_available(&manual_entry))ANSWER("Firmware already current");
            char id[33],dep[33]="";publisher_text(id,&offer_fw);
            int paired=feed_paired(&manual_entry);
            if(paired)publisher_text(dep,&offer_ld);
            unsigned change=!same_owner(&offer_fw,&installed.fw) || (paired && !same_owner(&offer_ld,&installed.loader));
            snprintf(out,cap,"FW %u 0 %u %u %u %s %s",manual_entry.fw,manual_entry.rollback,paired?manual_entry.recommended_loader:0,change,id,dep);return 0;
        }
        ANSWER(feed_status);
    }
    if(gh.job || ota.size || ota.trial || ota.waiting || local_probe==1 || stock || setup_busy())
        ANSWER("Adapter busy");
    if(!strcmp(cmd,"backup")){
        web->backup=1;ANSWER("Writing SD backup");
    }
    if(!strcmp(cmd,"restore") || !strcmp(cmd,"import")){
        if(strcmp(f->ssid,"RESTORE"))ANSWER("Confirm restore first.");
        snprintf(out,cap,"Restoring settings. Watch the OLED for the result.");
        return !strcmp(cmd,"restore")?WEB_RESTORE:WEB_IMPORT;
    }
    if(!strcmp(cmd,"reset") && !strcmp(f->ssid,"RESET")){
        snprintf(out,cap,"Resetting Pico settings. Keep power connected.");return WEB_FACTORY;
    }
    if(!strcmp(cmd,"sdloader")){
        if(ld_restart)ANSWER("Restart the Pico first.");
        web->sd_install=1;feed_offer=ld_ready=0;
        ANSWER("Checking signed SD loader");
    }
    if(web->mode!=WEB_LAN)ANSWER("Open setup on the home network.");
    if(!strcmp(cmd,"info")){
        if(!discover_source(f->prefs))ANSWER("Check the source URL.");
        ANSWER(feed_status);
    }
    if(!web_digit(f->slot,SOURCE_COUNT-1))ANSWER("Choose a saved source.");
    unsigned i=f->slot[0]-'0';
    if(i>=sources.count || !sources.items[i].enabled)ANSWER("Source disabled or missing.");
    unsigned permission=(!strcmp(cmd,"loader") || !strcmp(cmd,"load"))?ALLOW_LOADER:ALLOW_FW;
    if(!(permissions(&sources.items[i])&permission))ANSWER("Not authorized for this source");
    selected_source=i;auto_next=-1;feed_offer=ld_ready=0;
    if(!strcmp(cmd,"loader")){
        if(ld_restart)ANSWER("Restart the Pico to activate the loader.");
        memset(ld_choices+i,0,sizeof ld_choices[i]);
        feed_begin(sources.items[i].official?LD_CHANNEL:LD_CHECK,false);ANSWER(feed_status);
    }
    if(!strcmp(cmd,"check")){
        memset(fw_choices+i,0,sizeof fw_choices[i]);
        gh.review=true;feed_begin(FEED_CHECK,false);ANSWER(feed_status);
    }
    if(!strcmp(cmd,"load") && ld_choices[i].generation){
        ld_offer=ld_choices[i];offer_ld=ld_owners[i];
        if(ld_restart || !ld_prepare())ANSWER("Loader requires newer firmware or free space.");
        feed_begin(LD_INSTALL,false);ANSWER(feed_status);
    }
    if(!strcmp(cmd,"install") && fw_choices[i].generation){
        if(!ota.enabled)ANSWER("OTA unavailable. Check firmware partition layout and initialization.");
        if(!cache_victim_ready)ANSWER("Flash writer unavailable. Restart the Pico.");
        if(ota_busy())ANSWER("Adapter busy. Stop Dreamcast activity and wait 5 seconds.");
        offer_fw=fw_owners[i];
        if(!feed_fw_available(fw_choices+i))ANSWER("No applicable firmware update");
        if(ld_restart)ANSWER("Restart the Pico to activate the loader first.");
        start_firmware(fw_choices+i,false);ANSWER(feed_status);
    }
    ANSWER("Check the selected source first.");
#undef ANSWER
}
static int feed_reset(void){
    // No SD writes, device key erasure, application erase or vendor image erase.
    if(setup_busy() || !cache_victim_ready || !dual_configure(0))return 0;
    // Reset preferences without relabelling installed third-party images
    // as official. The original bank-owned loader survives this operation.
    source_defaults();
    release_book reset=installed;
    reset.loader=reset.pair;
    memset(reset.selected,0,sizeof reset.selected);
    if(!save_book((feed_record){.installed=feeds.installed,.seen=feeds.seen},NULL,&reset))return 0;
    for(unsigned i=0;i<2;i++){
        unsigned bank=SERVICE_BASE+i*SERVICE_SLOT;
        if(!memcmp(cache_at(bank),"M2W-BNK1",8)){
            for(unsigned j=SERVICE_SLOT;j;j-=4096)
                if(!cache_write(bank+j-4096,NULL,4096))return 0;
        }
        unsigned off=NET_BASE+i*4096;
        if(!memcmp(cache_at(off),"M2W-NET1",8) && !cache_write(off,NULL,4096))return 0;
        off=FEED_BASE+i*FEED_SLOT;
        if(off!=feed_addr && feed_owned(off)){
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
        if((ld_owned(i) || !memcmp(cache_at(off),"M2W-PKG1",8) || !memcmp(cache_at(off),"M2W-DNT1",8))
            && !cache_write(off,NULL,4096))return 0;
    }
    return 1;
}
