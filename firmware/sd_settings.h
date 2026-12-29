// Config and authenticated vault format. Storage and entropy supplied by sd_import.h.
#pragma once
#include <stdint.h>
#include <string.h>
#include "mbedtls/gcm.h"
#include "mbedtls/platform_util.h"
typedef struct {
    char ssid[33],pass[65];
    uint8_t pairing[32];
} sd_secrets;
typedef struct {
    uint8_t enabled;
    char name[33],email_hash[33];
} dc_settings;
static int dc_valid(const dc_settings *d){
    return d->enabled<=1 && !d->name[32] && !d->email_hash[32] &&
        (!d->name[0] || (d->name[0]!=' ' && d->name[strlen(d->name)-1]!=' ' &&
        !d->name[strspn(d->name,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ._-")])) &&
        (!d->email_hash[0] || strspn(d->email_hash,"0123456789abcdef")==32);
}
typedef struct {
    dc_settings presence;
    sd_secrets secret;
    uint8_t lan,ip[4],mask[4],gw[4],dns[4],afo[4];
    uint8_t debug,patch,ota,debug_ip[4],patch_ip[4];
    unsigned profiles;
    uint8_t bba_force,gamespy_off;
} sd_settings;
typedef struct {
    uint8_t magic[4],generation[4],nonce[12],cipher[sizeof(sd_secrets)],tag[16];
} sd_vault;
static unsigned vault_number(const sd_vault *v){
    unsigned n;
    memcpy(&n,v->generation,4);
    return n;
}
static int vault_crypt(int seal,sd_vault *v,sd_secrets *s,const uint8_t key[32]){
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key,256);
    if(!rc && seal)rc=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,sizeof(*s),
        v->nonce,12,(uint8_t*)v,8,(uint8_t*)s,v->cipher,16,v->tag);
    else if(!rc)rc=mbedtls_gcm_auth_decrypt(&ctx,sizeof(*s),v->nonce,12,(uint8_t*)v,8,
        v->tag,16,v->cipher,(uint8_t*)s);
    mbedtls_gcm_free(&ctx);
    return !rc;
}
static int sd_hex(unsigned char c){
    if(c>='0' && c<='9')return c-'0';
    if(c>='a' && c<='f')return c-'a'+10;
    if(c>='A' && c<='F')return c-'A'+10;
    return -1;
}
static int sd_addr(const char *s,uint8_t ip[4]){
    for(int i=0;i<4;i++){
        int n=0;
        if(*s<'0'||*s>'9')return 0;
        do{
            n=10*n+*s++-'0';
            if(n>255)return 0;
        }while(*s>='0' && *s<='9');
        ip[i]=n;
        if(i<3 && *s++!='.')return 0;
    }
    return !*s;
}
static uint32_t sd_num(const uint8_t ip[4]){
    return ((uint32_t)ip[0]<<24)|((uint32_t)ip[1]<<16)|((unsigned)ip[2]<<8)|ip[3];
}
static int sd_unicast(const uint8_t ip[4]){
    return ip[0] && ip[0]<224 && ip[0]!=127;
}
static int sd_paired(const sd_secrets *s){
    static const uint8_t zero[32]={0};
    return memcmp(s->pairing,zero,32)!=0;
}
// Values after '=' are literal, including spaces or '#'. Mask with a run of '@'.
static int sd_parse(char *text,unsigned len,sd_settings *cfg,int *dirty){
    static const char *const names[]={"ssid","password","pairing_key","network","address",
        "netmask","gateway","dns","afo","debug","debug_host","patches","patch_host","ota","vpn_profiles","wired_only","bba_force","dcnow","dcnow_name","dcnow_email_hash","gamespy_fix"};
    unsigned seen=0;
    *dirty=0;
    cfg->bba_force=cfg->gamespy_off=0;
    memset(&cfg->presence,0,sizeof cfg->presence);
    if(memchr(text,0,len))return 0;
    for(unsigned pos=0;pos<len;){
        unsigned end=pos;
        while(end<len && text[end]!='\r' && text[end]!='\n')end++;
        char *line=text+pos;unsigned count=end-pos;
        pos=end+1;
        if(!count || *line=='#' || *line==';')continue;
        char *eq=memchr(line,'=',count);
        if(!eq)return 0;
        unsigned i=0;
        for(;i<21;i++)if(strlen(names[i])==(size_t)(eq-line) && !memcmp(names[i],line,eq-line))break;
        if(i==21 || (seen&(1u<<i)))return 0;
        seen|=1u<<i;
        char val[66]={0};
        unsigned n=(unsigned)(text+end-eq-1);
        if(n>64)return 0;
        memcpy(val,eq+1,n);
        if(i<=2){
            if(n && strspn(val,"@")==n){
                if(i==2 && !sd_paired(&cfg->secret))return 0;
                continue;
            }
            if(i==2){
                if(n && n!=64)return 0;
                memset(cfg->secret.pairing,0,32);
                for(unsigned j=0;j<n;j+=2){
                    int a=sd_hex(val[j]),b=sd_hex(val[j+1]);
                    if(a<0 || b<0)return 0;
                    cfg->secret.pairing[j/2]=16*a+b;
                }
            }else{
                if(!i?(!n || n>32):(n<8 || n>63))return 0;
                char *dst=i?cfg->secret.pass:cfg->secret.ssid;
                memset(dst,0,i?65:33);memcpy(dst,val,n);
            }
            if(i==2 && n && !sd_paired(&cfg->secret))return 0;
            mbedtls_platform_zeroize(val,sizeof val);
            if(n){memset(eq+1,'@',n);*dirty=1;}
        }else if(i==3){
            if(!strcmp(val,"static"))cfg->lan=1;
            else if(!strcmp(val,"upnp"))cfg->lan=2;
            else if(strcmp(val,"dhcp"))return 0;
        }else if(i==9 || i==11 || i==13){
            if(n!=1 || (val[0]!='0' && val[0]!='1'))return 0;
            *(i==9?&cfg->debug:i==11?&cfg->patch:&cfg->ota)=val[0]-'0';
        }else if(i==20){
            if(n!=1 || (val[0]!='0' && val[0]!='1'))return 0;
            cfg->gamespy_off=val[0]=='0';
        }else if(i>=17){
            if(i==17){
                if(n!=1 || (val[0]!='0' && val[0]!='1'))return 0;
                cfg->presence.enabled=val[0]-'0';
            }else{
                if(n>32)return 0;
                memcpy(i==18?cfg->presence.name:cfg->presence.email_hash,val,n+1);
            }
            if(!dc_valid(&cfg->presence))return 0;
        }else if(i==16){
            if(n!=1 || (val[0]!='0' && val[0]!='1'))return 0;
            cfg->bba_force=val[0]-'0';
        }else if(i==15){
            if(strcmp(val,"1"))return 0;
            memset(cfg->secret.ssid,0,sizeof cfg->secret.ssid);
            memset(cfg->secret.pass,0,sizeof cfg->secret.pass);
        }else if(i==14){
            if(n!=1 || val[0]<'0' || val[0]>'8')return 0;
            cfg->profiles=val[0]-'0';
        }else{
            uint8_t *dst=i==4?cfg->ip:i==5?cfg->mask:i==6?cfg->gw:i==7?cfg->dns:
                i==8?cfg->afo:i==10?cfg->debug_ip:cfg->patch_ip;
            if(!sd_addr(val,dst))return 0;
        }
    }
    if((seen&7)!=7 || (!(seen&(1u<<15)) && (!cfg->secret.ssid[0] || !cfg->secret.pass[0])) ||
       ((seen&(1u<<15)) && (cfg->secret.ssid[0] || cfg->secret.pass[0])) ||
       !sd_unicast(cfg->dns) || !sd_unicast(cfg->afo) ||
       (cfg->debug && !sd_unicast(cfg->debug_ip)) ||
       (cfg->patch && !sd_unicast(cfg->patch_ip)) ||
       (cfg->ota && !cfg->patch) ||
       ((cfg->patch || cfg->profiles) && !sd_paired(&cfg->secret)))return 0;
    if(cfg->lan==1){
        uint32_t a=sd_num(cfg->ip),b=sd_num(cfg->gw),h=~sd_num(cfg->mask);
        if(!sd_unicast(cfg->ip) || !sd_unicast(cfg->gw) || h<3 || h==UINT32_MAX ||
           (h&(h+1)) || ((a^b)&~h) || a==b || !(a&h) || (a&h)==h || !(b&h) || (b&h)==h)return 0;
    }
    return 1;
}
