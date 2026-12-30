#pragma once
#include "net_profiles.h"
#include "mbedtls/md5.h"
static int web_email_hash(char *s,char hash[33]){
    while(*s==' ')s++;
    size_t n=strlen(s);
    while(n && s[n-1]==' ')s[--n]=0;
    char *at=strchr(s,'@');
    if(!at || at==s || !at[1] || strchr(at+1,'@'))return 0;
    for(char *p=s;*p;p++){
        if((unsigned char)*p<33 || (unsigned char)*p>126)return 0;
        if(*p>='A' && *p<='Z')*p+='a'-'A';
    }
    unsigned char digest[16];
    if(mbedtls_md5((unsigned char*)s,n,digest))return 0;
    for(unsigned i=0;i<16;i++)snprintf(hash+2*i,3,"%02x",digest[i]);
    return 1;
}
enum { WEB_AP=1,WEB_LAN,WEB_JOIN,WEB_SAVE,WEB_STOP,WEB_RECOVER,WEB_FORCE_AP,WEB_SERVICES };
typedef struct {
    struct tcp_pcb *pcb;
    uint32_t opened;
    unsigned used;
#ifdef M2W_DUAL_BOOT
    unsigned stock_offset;
    char data[6145];
#else
    char data[3073];
#endif
} web_client;
typedef struct {
    web_client clients[3];
    struct tcp_pcb *listen;
    struct udp_pcb *udp;
    struct netif *net;
    uint8_t leases[4][6],lease[4];
    char host[16],pin[5],token[33],page[5120];
    uint8_t packet[600];
    sd_settings next;
#ifdef M2W_FEEDS
    bulk_config bulk;
    source_list prefs;
    unsigned backup,legacy,has_backup,sd_install,notice_ack;
#endif
    unsigned autold,github,priority,autoarm;
    unsigned capable,dual,installed,mode,action,failures,slot,ethernet,changed,radio;
} web_state;
static web_state *web;

static int web_active(unsigned action,uint32_t elapsed){
    return !action && elapsed<300000u;
}
// Read-only snapshots do not contain Wi-Fi passwords, pairing keys or the PIN.
static void web_snapshot(char *out,size_t cap,int login){
    const sd_settings *c=&web->next;
    uint8_t dc_ip[4]={0},mac[6]={0};
#ifdef M2W_SPLIT
    if(game_live())memcpy(dc_ip,&game_ip,4);
#endif
#ifdef M2W_BBA
    memcpy(mac,eth_dc,6);
#endif
    int pos=snprintf(out,cap,"{\"dcip\":\"" WEB_IP "\",\"bbamac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"token\":\"%s\",\"host\":\"%s\",\"mac\":\"%s\","
        "\"storage\":\"%s\",\"interface\":\"%s\",\"mask\":\"" WEB_IP "\",\"gateway\":\"" WEB_IP "\","
        "\"slot\":%u,\"paired\":%d,\"vpn\":%u,\"afo\":\"" WEB_IP "\",\"debug\":%u,"
        "\"debughost\":\"" WEB_IP "\",\"patch\":%u,\"patchhost\":\"" WEB_IP "\","
        "\"dcnow\":%u,\"dcname\":\"%s\",\"hasemail\":%u,"
        "\"capable\":%u,\"ota\":%u,\"dual\":%u,\"installed\":%u,\"profiles\":[",
        WEB_OCTETS(dc_ip),mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],
        login?web->token:"",web->host,panel_mac,profile_card?"SD card":"Pico flash",
        web->mode==WEB_AP?"Setup AP":web->ethernet?"USB Ethernet":"Wi-Fi",
        WEB_OCTETS(c->mask),WEB_OCTETS(c->gw),web->slot,sd_paired(&c->secret),c->profiles,
        WEB_OCTETS(c->afo),c->debug,WEB_OCTETS(c->debug_ip),c->patch,WEB_OCTETS(c->patch_ip),
        c->presence.enabled,login?c->presence.name:"",login && c->presence.email_hash[0],
        web->capable,
#ifdef M2W_FEEDS
        (feeds.automatic&3)==2 && c->ota,
#else
        c->ota,
#endif
        web->dual,web->installed);
#ifdef M2W_FEEDS
    if(pos>0 && (size_t)pos<cap){
        pos-=strlen("\"profiles\":[");
        pos+=snprintf(out+pos,cap-pos,"\"bulk\":%u,\"bulkmax\":%u,\"bulkapp\":%u,\"autold\":%u,\"github\":%u,\"priority\":%u,\"autoarm\":%u,\"profiles\":[",
                      bulk_limit(link_bulk),bulk_limit(link_bulk),!feeds.bulk.locked,
                      !!(feeds.automatic&4),feeds.github,feeds.first,(feeds.automatic&3)==1);
    }
#endif
    for(unsigned i=0;i<4 && pos>0 && (size_t)pos<cap;i++){
        net_profile p={0};
        if(i==web->slot)profile_capture(&p,c);
        else if(login)p=networks.slots[i];
        char hex[65]={0};
        for(unsigned j=0;j<32 && p.ssid[j];j++)snprintf(hex+2*j,3,"%02x",(unsigned char)p.ssid[j]);
        pos+=snprintf(out+pos,cap-pos,"%s{\"ssid\":\"%s\",\"used\":%u,\"lan\":%u,\"bba\":%u,\"gamespy\":%u,\"ip\":\"" WEB_IP "\",\"dns\":\"" WEB_IP "\"}",
            i?",":"",hex,p.used,p.lan&63,p.lan>>7,!(p.lan&64),WEB_OCTETS(p.ip),WEB_OCTETS(p.dns));
        mbedtls_platform_zeroize(&p,sizeof p);
    }
#ifdef M2W_FEEDS
    if(login && pos>0 && (size_t)pos<cap){
        unsigned boot=0,origin=0;
        char fw_id[33],ld_id[33];
        publisher_text(fw_id,&installed.fw);publisher_text(ld_id,&installed.loader);
#ifdef M2W_LOADER_BUS
        unsigned seq=boot_seq;
        boot=boot_release;origin=boot_source;
        if((seq&1) || seq!=boot_seq)origin=0;
#endif
        pos+=snprintf(out+pos,cap-pos,"],\"boot\":%u,\"origin\":%u,\"sdlog\":%u,\"logkb\":%u,\"card\":%u,\"legacy\":%u,\"backup\":%u,\"fw\":%u,\"loader\":%u,\"sdpos\":%u,\"sden\":%u,\"fwid\":\"%s\",\"ldid\":\"%s\",\"sources\":[",
            boot,origin,sources.sd_log,sources.log_kb,!!card_present,web->legacy,web->has_backup,feeds.installed,ld_available?ld_active.release:0,sd_position(),!sources.sd_disabled,fw_id,ld_available?ld_id:"");
        for(unsigned i=0;i<sources.count && pos>0 && (size_t)pos<cap;i++){
            const source_item *s=&sources.items[i];
            pos+=snprintf(out+pos,cap-pos,"%s[\"%s\",\"%s\",\"%s\",%u,%u,%u,%u]",i?",":"",s->name,s->url,s->key,s->enabled,s->automatic&1,s->official,s->automatic>>1);
        }
    }
#endif
    if(pos>0 && (size_t)pos+3<=cap)memcpy(out+pos,"]}",3);
    else snprintf(out,cap,"Settings response too large.");
}
static int web_digit(const char *s,int max){
    return s[0]>='0' && s[0]<='0'+max && !s[1];
}
#ifdef M2W_FEEDS
static unsigned source_action(web_fields *,char *,size_t);
#endif
static unsigned web_submit(web_fields *f,char *out,size_t cap){
#define REJECT(msg) do{snprintf(out,cap,"%s",msg);return 0;}while(0)
    if(!strcmp(f->action,"view")){web_snapshot(out,cap,0);return 0;}
    if(!strcmp(f->action,"login")){
        if(strlen(f->pin)!=4 || strcmp(f->pin,web->pin)){
            snprintf(out,cap,"Incorrect PIN. Check the display.");
            return ++web->failures>=5?WEB_STOP:0;
        }
        uint8_t rnd[16];sd_random(rnd,sizeof rnd);
        for(unsigned i=0;i<16;i++)snprintf(web->token+2*i,3,"%02x",rnd[i]);
        web_snapshot(out,cap,1);return 0;
    }
    if(!web->token[0] || strcmp(f->token,web->token))REJECT("Sign in again.");
#ifdef M2W_FEEDS
    if(!strncmp(f->action,"src",3))return source_action(f,out,cap);
    if(gh.job || local_probe==1 || local_probe==3)REJECT("Wait for the source operation to finish.");
#endif
    if(!strcmp(f->action,"exit")){
        snprintf(out,cap,"Setup closed. No settings were saved.");
        return WEB_STOP;
    }
    if(!strcmp(f->action,"ap") && web->mode==WEB_LAN){
        snprintf(out,cap,"Join the setup network on the OLED. Open http://192.168.4.1/");
        return WEB_FORCE_AP;
    }
    if(strcmp(f->action,"save") || !web_digit(f->slot,3) || !web_digit(f->lan,2) ||
        !web_digit(f->debug,1) || !web_digit(f->patch,1) || !web_digit(f->ota,1) ||
        !web_digit(f->dual,1))REJECT("Missing or invalid settings.");
    unsigned slot=f->slot[0]-'0',dual=f->dual[0]-'0';
    if(dual && (!web->capable || !web->installed))REJECT("Verify or install the approved Pico2Maple firmware first.");
    sd_settings next=web->next;
    if(slot!=web->slot)profile_apply(&next,&networks.slots[slot]);
    if(*f->ssid){
        if(*f->password){
            if(strlen(f->password)<8 || strlen(f->password)>63)REJECT("Use an 8 to 63 byte Wi-Fi password.");
            memcpy(next.secret.pass,f->password,65);
        }else if(strcmp(next.secret.ssid,f->ssid) || !next.secret.pass[0])REJECT("Enter the Wi-Fi password for this network.");
        memcpy(next.secret.ssid,f->ssid,33);
    }else{
        if(!web->ethernet)REJECT("A Wi-Fi network is required without Ethernet.");
        memset(next.secret.ssid,0,33);memset(next.secret.pass,0,65);
    }
    if(*f->dcnow){
        if(!web_digit(f->dcnow,1) || !web_digit(f->dcclear,1))REJECT("Invalid DCNow options.");
        next.presence.enabled=f->dcnow[0]-'0';
        memcpy(next.presence.name,f->dcname,33);
        if(!dc_valid(&next.presence))REJECT("Use letters, numbers, spaces, dots, underscores or hyphens in the name.");
        if(*f->dcemail && *f->dcclear=='1')REJECT("Enter an email or clear it, not both.");
        if(*f->dcclear=='1')memset(next.presence.email_hash,0,33);
        if(*f->dcemail && !web_email_hash(f->dcemail,next.presence.email_hash))REJECT("Check the email address.");
    }
    if(*f->gamespy){
        if(!web_digit(f->gamespy,1))REJECT("Invalid GameSpy setting.");
        next.gamespy_off=f->gamespy[0]=='0';
    }
    if(*f->bba){
        if(!web_digit(f->bba,1))REJECT("Invalid BBA mode.");
        next.bba_force=f->bba[0]-'0';
    }
    next.lan=f->lan[0]-'0';
    if(!sd_addr(f->ip,next.ip) || (next.lan==1 && (!sd_unicast(next.ip) ||
        (web->mode==WEB_LAN && (web->ethernet || !strcmp(next.secret.ssid,web->next.secret.ssid)) &&
        !web_candidate(next.ip,web->lease,next.mask,next.gw)))))REJECT("Check the Dreamcast address and subnet.");
    if(!sd_addr(f->dns,next.dns) || !sd_unicast(next.dns))REJECT("Enter a valid DNS server.");
    if(!sd_addr(f->afo,next.afo) || !sd_unicast(next.afo))REJECT("Enter a valid Alien Front Online address.");
    next.debug=f->debug[0]-'0';next.patch=f->patch[0]-'0';next.ota=f->ota[0]-'0';
    if(!sd_addr(f->debughost,next.debug_ip) || (next.debug && !sd_unicast(next.debug_ip)))
        REJECT("Enter the debug server IPv4 address.");
    if(!sd_addr(f->patchhost,next.patch_ip) || (next.patch && !sd_unicast(next.patch_ip)))
        REJECT("Enter the patch server IPv4 address.");
#ifdef M2W_FEEDS
    if(!bulk_parse(&web->bulk,f->bulk,f->bulk,"1"))REJECT("Use 128 to 1012 bytes in steps of 4.");
    if(!sources_parse(&web->prefs,f->prefs))REJECT("Check source URLs, keys, priorities and SD log size.");
    if(!trust_changes(&web->prefs,f->consent))REJECT("Check the source and confirm trust before saving.");
    next.patch=next.ota=0;
    web->github=1;web->priority=1;web->autoarm=0;web->autold=0;
    for(unsigned i=0;i<web->prefs.count;i++)web->autoarm|=web->prefs.items[i].automatic&1;
#else
    if(next.ota && !next.patch)REJECT("Enable the patch server for OTA.");
    if(*f->pair){
        if(strlen(f->pair)!=64)REJECT("Pairing keys require 64 hexadecimal digits.");
        for(unsigned i=0;i<32;i++){
            int a=sd_hex(f->pair[2*i]),b=sd_hex(f->pair[2*i+1]);
            if(a<0 || b<0)REJECT("Invalid pairing key.");
            next.secret.pairing[i]=16*a+b;
        }
        if(!sd_paired(&next.secret))REJECT("Invalid pairing key.");
        if(next.profiles && memcmp(next.secret.pairing,web->next.secret.pairing,32))
            REJECT("Reprovision the VPN profiles with the new pairing key using the setup tool.");
    }
    if(next.patch && !sd_paired(&next.secret))REJECT("Enter a pairing key to enable the patch server.");
#endif
    int join=web->mode==WEB_AP || (!web->ethernet &&
        (strcmp(next.secret.ssid,web->next.secret.ssid) || strcmp(next.secret.pass,web->next.secret.pass)));
    if(!join && next.debug && (!web->next.debug || memcmp(next.debug_ip,web->next.debug_ip,4))){
        uint32_t ip=sd_num(next.debug_ip),mask=sd_num(next.mask),host=sd_num(web->lease);
        if(((ip^host)&mask) || ip==host || !(ip&~mask) || (ip&~mask)==~mask)
            REJECT("Enter a debug server on the Pico's local subnet.");
    }
    web->slot=slot;web->dual=dual;web->next=next;
    mbedtls_platform_zeroize(&next,sizeof next);
    if(web->next.debug)
        snprintf(out,cap,"Checking settings. Debug server " WEB_IP ". Check the Pico display for confirmation. Keep power connected.",WEB_OCTETS(web->next.debug_ip));
    else snprintf(out,cap,"Checking settings. Watch the OLED for the result. Keep power connected.");
    return join?WEB_JOIN:WEB_SAVE;
#undef REJECT
}
