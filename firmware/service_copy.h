#pragma once
// One-shot, explicit migration. Ordinary SD boots never overwrite Pico settings.
#define COPY_FILE "0:/M2W/COPY.TXT"
static int copy_requested;
static int copy_profiles(const uint8_t key[32]){
    // Inspect the onboard slots without changing the active SD session.
    unsigned generation=net_generation,target=net_target;
    profile_set saved=networks;
    profile_card=0;net_generation=net_target=0;
    int found=profile_read(key);
    int same=found>0 && !memcmp(&networks,&saved,sizeof saved);
    networks=saved;
    int ok=found>=0 && (same || profile_write(key));
    profile_card=1;net_generation=generation;net_target=target;
    mbedtls_platform_zeroize(&saved,sizeof saved);
    return ok;
}
static int copy_services(const uint8_t key[32]){
    service_config c={.format="M2WSVC01",.debug=settings.debug,.patch=settings.patch,
        .ota=settings.ota,.count=settings.profiles};
    memcpy(c.pair,settings.secret.pairing,32);memcpy(c.afo,settings.afo,4);
    memcpy(c.patch_ip,settings.patch_ip,4);memcpy(c.debug_ip,settings.debug_ip,4);
    unsigned cap=c.count*12316u+1,len=0;
    uint8_t *buf=malloc(cap);
    int ok=buf!=NULL;
    for(unsigned i=0;ok && i<c.count;i++){
        char path[32];
        snprintf(path,sizeof path,"0:/M2W/VPN%u.BIN",i);
        int n=sd_read_file(path,buf+len,12316);
        if(n<=28)ok=0;
        else {c.lengths[i]=n;len+=n;}
    }
    if(ok){
        sd_settings prior={0};
        service_load(&prior,key);
        mbedtls_platform_zeroize(&prior,sizeof prior);
        ok=service_save_with_presence(&settings.presence,&c,buf,len,key);
        service_addr=service_generation=0; // keep using the inserted card
    }
    if(buf){mbedtls_platform_zeroize(buf,cap);free(buf);}
    mbedtls_platform_zeroize(&c,sizeof c);
    return ok;
}
static void copy_from_card(void){
    if(!copy_requested || !profile_card || loader_seen ||
       (watchdog_hw->ctrl&WATCHDOG_CTRL_ENABLE_BITS))return;
    for(int i=0;i<100 && !cache_victim_ready;i++)sleep_ms(1);
    if(!cache_victim_ready || loader_seen)return;
    panel_message("COPY TO PICO","DO NOT POWER OFF");
    uint8_t key[32];
    int ok=sd_device_key(key) && sd_mount() && copy_services(key) && copy_profiles(key);
    mbedtls_platform_zeroize(key,sizeof key);
    if(ok){
        card_start=sys_now();
        ok=f_unlink(COPY_FILE)==FR_OK;
    }
    sd_unmount();
    panel_message(ok?"COPY VERIFIED":"COPY FAILED",ok?"PICO SETTINGS SAVED":"CHECK CARD");
    sleep_ms(1800);
}
