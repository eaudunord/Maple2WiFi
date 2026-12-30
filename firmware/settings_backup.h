#pragma once
// Settings are device-bound. VPN files are already sealed individually and
// their combined digest is authenticated by the backup envelope.
#define BACKUP_FILE "0:/M2W/SETTINGS.BIN"
#define BACKUP_TMP "0:/M2W/SETTINGS.NEW"
#define BACKUP_OLD "0:/M2W/SETTINGS.OLD"
typedef struct {
    profile_set net;
    source_list prefs;
    service_manifest svc;
    bulk_config bulk;
    uint8_t dual;
} backup_settings;
typedef struct {
    uint8_t magic[8],iv[12],tag[16],cipher[sizeof(backup_settings)];
} backup_header;
static int backup_crypt(backup_header *h,backup_settings *s,const uint8_t *key,int save){
    if(save){memcpy(h->magic,"M2W-BK01",8);sd_random(h->iv,12);}
    if(memcmp(h->magic,"M2W-BK01",8))return 0;
    mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    if(!rc && save)rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof *s,h->iv,12,
        h->magic,8,(uint8_t*)s,h->cipher,16,h->tag);
    else if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,sizeof *s,h->iv,12,h->magic,8,
        h->tag,16,h->cipher,(uint8_t*)s);
    mbedtls_gcm_free(&ctx);
    return !rc;
}
static int backup_file(int save,const uint8_t *key,backup_settings *s,backup_header *h){
    unsigned n=0;UINT got;
    if(save){
        if(!net_generation || !service_addr || !service_check(service_addr,key,&s->svc) ||
           !service_valid(&s->svc.config,&n))return 0;
        s->net=networks;s->prefs=sources;s->dual=dual_enabled();s->bulk=link_bulk;
        if(!backup_crypt(h,s,key,1))return 0;
        FRESULT rc=f_mkdir("0:/M2W");
        if((rc!=FR_OK && rc!=FR_EXIST) || f_open(&sd_file,BACKUP_TMP,FA_WRITE|FA_CREATE_ALWAYS)!=FR_OK)return 0;
        int ok=f_write(&sd_file,h,sizeof *h,&got)==FR_OK && got==sizeof *h;
        for(unsigned pos=0;ok && pos<n;pos+=1024){
            unsigned take=n-pos>1024?1024:n-pos;
            card_start=sys_now();memcpy(sd_text,cache_at(service_addr+512+pos),take);
            ok=f_write(&sd_file,sd_text,take,&got)==FR_OK && got==take;
        }
        if(f_close(&sd_file)!=FR_OK || !ok)return 0;
    }
    card_start=sys_now();
    if(f_open(&sd_file,save?BACKUP_TMP:BACKUP_FILE,FA_READ)!=FR_OK){
        if(save || f_open(&sd_file,BACKUP_OLD,FA_READ)!=FR_OK)return 0;
    }
    int ok=f_read(&sd_file,h,sizeof *h,&got)==FR_OK && got==sizeof *h && backup_crypt(h,s,key,0) &&
        s->net.selected<4 && s->net.slots[s->net.selected].used && s->prefs.count<=SOURCE_COUNT &&
        s->prefs.count && service_valid(&s->svc.config,&n) && dc_valid(&s->svc.presence) &&
        f_size(&sd_file)==sizeof *h+n;
    uint8_t *vpn=ok && n?malloc(n):NULL;
    if(n && !vpn)ok=0;
    if(ok && n)ok=f_read(&sd_file,vpn,n,&got)==FR_OK && got==n && feed_hash(vpn,n,s->svc.digest);
    ok=f_close(&sd_file)==FR_OK && ok && !setup_busy();
    if(ok && save){
        if(f_stat(BACKUP_FILE,NULL)==FR_OK){
            f_unlink(BACKUP_OLD);
            ok=f_rename(BACKUP_FILE,BACKUP_OLD)==FR_OK;
        }
        if(ok)ok=f_rename(BACKUP_TMP,BACKUP_FILE)==FR_OK;
        if(ok)f_unlink(BACKUP_OLD);
    }else if(ok){
        if(s->dual && !dual_stock_ok())ok=0;
        if(ok)ok=service_save_with_presence(&s->svc.presence,&s->svc.config,n?vpn:h->magic,n,key);
        if(ok){
            networks=s->net;sources=s->prefs;refresh_official();
            feed_record next=feeds;next.bulk=s->bulk;next.automatic=next_source(0,1)>=0;
            next.github=1;next.first=1;
            ok=profile_write(key) && feed_save(next,NULL) && dual_configure(s->dual);
        }
    }
    if(vpn){mbedtls_platform_zeroize(vpn,n);free(vpn);}
    return ok;
}
static int backup_run(int save){
    uint8_t key[32];
    backup_settings *s=calloc(1,sizeof *s);
    backup_header *h=malloc(sizeof *h);
    int ok=s && h && sd_device_key(key) && sd_mount() && backup_file(save,key,s,h);
    sd_unmount();mbedtls_platform_zeroize(key,sizeof key);
    if(s){mbedtls_platform_zeroize(s,sizeof *s);free(s);}
    free(h);return ok;
}
// Explicit migration of the previous card format. Never invoked on boot.
static int legacy_import(void){
    uint8_t key[32];
    if(sd_load() || !sd_device_key(key))return 0;
    profile_card=1;net_generation=net_target=0;memset(&networks,0,sizeof networks);
    int ok=sd_mount() && profile_read(key)>=0;
    if(ok){
        profile_capture(&networks.slots[networks.selected],&settings);
        ok=copy_services(key) && copy_profiles(key);
    }
    profile_card=0;sd_unmount();mbedtls_platform_zeroize(key,sizeof key);
    return ok;
}
