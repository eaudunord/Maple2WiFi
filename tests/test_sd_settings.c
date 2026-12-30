// Build with Mbed TLS. In-memory SD with injectable failures.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#define SD_HOST_TEST
static unsigned char card[5][2048];
static int lengths[5],writes,fail,wrong;
static int sd_mount(void){return 1;}
static void sd_unmount(void){}
static void sd_random(uint8_t *p,unsigned n){static uint8_t nonce;memset(p,++nonce,n);}
static int sd_device_key(uint8_t *k){memset(k,1+wrong,32);return 1;}
static int file_index(const char *p){
    if(strstr(p,"NET"))return strstr(p,"NET0")?3:4;
    return strstr(p,"CONFIG")?0:strstr(p,"SAFE0")?1:2;
}
static int sd_read_file(const char *name,void *data,unsigned n){
    int i=file_index(name);assert(lengths[i]<=(int)n);
    memcpy(data,card[i],lengths[i]);return lengths[i];
}
static int sd_write_file(const char *name,const void *data,unsigned n,int existing){
    int i=file_index(name);
    if(++writes==fail)return 0;
    assert((i==0)==existing);
    memcpy(card[i],data,n);lengths[i]=n;return 1;
}
#include "sd_import.h"
#include "setup_form.h"
#include "setup_dhcp.h"
static const char panel_mac[]="00:11:22:33:44:55";
#define PROFILE_HOST_TEST
#define SD_KEY_AT 0
#define PICO_FLASH_SIZE_BYTES 12288
static uint8_t fake_flash[PICO_FLASH_SIZE_BYTES];
static const uint8_t *cache_at(unsigned at){return fake_flash+at;}
static int cache_write(unsigned at,const uint8_t *data,unsigned len){
    assert(at>=4096 && at+len<=sizeof fake_flash);
    if(!data)memset(fake_flash+at,255,len);
    else memcpy(fake_flash+at,data,len);
    return 1;
}
#include "setup_pages.h"
static void reset_profiles(void){
    memset(&networks,0,sizeof networks);net_generation=net_target=0;
}
static void profiles(sd_settings saved){
    uint8_t key[32]={4};
    memset(fake_flash,255,sizeof fake_flash);
    assert(!profile_read(key));
    for(unsigned i=0;i<4;i++){
        saved.ip[3]=90+i;
        snprintf(saved.secret.ssid,33,"Network<%u>",i);
        profile_capture(&networks.slots[i],&saved);
        networks.selected=i;
        assert(profile_write(key));
        reset_profiles();
        assert(profile_read(key)==1 && networks.selected==i && net_generation==i+1);
    }
    assert(networks.slots[0].ip[3]==90 && networks.slots[3].ip[3]==93);
    profile_card=1;reset_profiles();assert(!profile_read(key));
    strcpy(saved.secret.ssid,"SD network");
    profile_capture(&networks.slots[1],&saved);
    networks.selected=1;
    assert(profile_write(key));reset_profiles();
    assert(profile_read(key)==1 && networks.selected==1 && !strcmp(networks.slots[1].ssid,"SD network"));
    profile_card=0;reset_profiles();
    assert(profile_read(key)==1 && networks.selected==3);
    fake_flash[NET_BASE+4096+32]^=1;reset_profiles();
    assert(profile_read(key)==1 && networks.selected==2);
    key[0]++;reset_profiles();assert(profile_read(key)==-1);
    key[0]--;assert(profile_read(key)==1);
    setup_hold h={0};
    assert(!setup_gesture(&h,0,1,0) && !setup_gesture(&h,2999,0,0));
    assert(!setup_gesture(&h,4000,1,0) && setup_gesture(&h,7000,0,0)==3);
    assert(!setup_gesture(&h,8000,1,0) && !setup_gesture(&h,11000,1,0));
    assert(setup_gesture(&h,18000,1,0)==10 && !setup_gesture(&h,18700,0,0));
    assert(!setup_gesture(&h,20000,1,0) && !setup_gesture(&h,31000,1,1) && !setup_gesture(&h,32000,0,1));
    assert(!setup_gesture(&h,UINT32_MAX-2000,1,0) && setup_gesture(&h,1000,0,0)==3);
    for(unsigned i=0;i<3;i++){
        h=(setup_hold){0};
        assert(!front_event(&h,100,1,0) && !front_event(&h,175,0,0));
        assert(!front_event(&h,250,1,0) && !front_event(&h,325,0,0) && h.prompt);
        if(i!=2)assert(!front_event(&h,500,1,0));
        if(i==0)assert(front_event(&h,3500,1,0)==BUTTON_DCNET);
        if(i==1)assert(!front_event(&h,600,0,0));
        if(i==2)assert(!front_event(&h,5325,0,0));
        assert(!h.prompt && !front_event(&h,6000,0,0));
        assert(!front_event(&h,7000,1,1) && front_event(&h,7100,0,1)==BUTTON_CANCEL);
    }
    h=(setup_hold){0};
    int dcnet=0;
    for(unsigned pass=0;pass<2;pass++){
        unsigned t=pass*10000;
        assert(!front_event(&h,t,1,0) && !front_event(&h,t+75,0,0));
        unsigned second=t+(pass?650:150),end=second+(pass?400:75);
        assert(!front_event(&h,second,1,0) && !front_event(&h,end,0,0) && h.prompt);
        unsigned press=end+(pass?4875:175);
        assert(!front_event(&h,press,1,0));
        assert(!front_event(&h,press+2975,1,0) && h.prompt);
        if(front_event(&h,press+3000,!pass,0)==BUTTON_DCNET)dcnet=!dcnet;
        assert(dcnet==!pass && !h.prompt);
        assert(!front_event(&h,press+3050,0,0) && !h.first);
    }
    puts("DCNet and normal routing gestures, late hold and release boundary passed");
    puts("Verified four profiles, two media, interrupted slot recovery, key mismatch and setup gestures");
}
static void pages(sd_settings saved){
    web_state state={0};
    web=&state;
    char *dst=web->page;
    size_t cap=sizeof web->page;
    web->next=saved;
    strcpy(web->host,"192.0.2.33");strcpy(web->pin,"0123");
    sd_addr(web->host,web->lease);
    web_fields form={.pin="0123",.action="view",.slot="0",.lan="1",.ip="192.0.2.99",
        .debug="1",.patch="0",.ota="0",.dual="0",.debughost="192.0.2.5",.patchhost="0.0.0.0",
        .dns="192.0.2.10",.afo="192.0.2.3"};
    strcpy(form.ssid,saved.secret.ssid);
    web->mode=WEB_LAN;
    assert(!web_submit(&form,dst,cap) && strstr(dst,"192.0.2.33") && !strstr(dst,saved.secret.pass));
    strcpy(form.action,"save");
    assert(!web_submit(&form,dst,cap) && !strcmp(dst,"Sign in again."));
    strcpy(form.action,"exit");
    assert(!web_submit(&form,dst,cap) && !strcmp(dst,"Sign in again."));
    strcpy(form.action,"login");
    assert(!web_submit(&form,dst,cap) && strlen(web->token)==32);
    strcpy(form.token,web->token);
    strcpy(form.action,"exit");
    for(int i=0;i<2;i++){
        web->mode=i?WEB_AP:WEB_LAN;
        sd_settings before=web->next;
        assert(web_submit(&form,dst,cap)==WEB_STOP && strstr(dst,"Setup closed."));
        assert(!memcmp(&before,&web->next,sizeof before));
    }
    web->mode=WEB_LAN;
    strcpy(form.action,"view");
    assert(!web_submit(&form,dst,cap) && !strstr(dst,web->token));
    strcpy(form.action,"save");strcpy(form.ip,"192.0.2.1");
    assert(!web_submit(&form,dst,cap));
    strcpy(form.ip,"192.0.2.99");strcpy(form.dual,"1");web->capable=1;
    assert(!web_submit(&form,dst,cap) && strstr(dst,"approved"));
    web->installed=1;
    strcpy(form.bba,"2");assert(!web_submit(&form,dst,cap));
    assert(!web->next.gamespy_off);
    strcpy(form.gamespy,"2");strcpy(form.bba,"1");assert(!web_submit(&form,dst,cap));
    strcpy(form.gamespy,"0");
    strcpy(form.debughost,"193.0.2.5");
    assert(!web_submit(&form,dst,cap) && strstr(dst,"local subnet"));
    strcpy(form.debughost,"192.0.2.5");
    assert(web_submit(&form,dst,cap)==WEB_SAVE && web->dual && web->next.debug &&
        web->next.ip[3]==99 && web->next.dns[3]==10 && !strcmp(web->next.secret.pass,saved.secret.pass));
    assert(strstr(dst,"Debug server 192.0.2.5"));
    assert(web->next.bba_force && !web->next.presence.enabled);
    strcpy(form.dcnow,"1");strcpy(form.dcclear,"0");
    strcpy(form.dcname,"Example");strcpy(form.dcemail," Test@Example.COM ");
    assert(web_submit(&form,dst,cap)==WEB_SAVE);
    assert(!strcmp(web->next.presence.email_hash,"55502f40dc8b7c769880b10874abc9d0"));
    web_snapshot(dst,cap,0);assert(!strstr(dst,"Example") && !strstr(dst,"55502f40"));
    web_snapshot(dst,cap,1);assert(strstr(dst,"Example") && !strstr(dst,"55502f40"));
    form.dcemail[0]=0;
    net_profile profile={0};sd_settings copy={0};
    profile_capture(&profile,&web->next);profile_apply(&copy,&profile);
    assert(copy.gamespy_off && copy.bba_force && copy.lan==1);
    char config[768];int dirty;
    int len=web_ini(config,sizeof config,&web->next);
    assert(!strchr(strstr(config,"dcnow="),'@'));
    copy=web->next;copy.gamespy_off=0;copy.bba_force=0;memset(&copy.presence,0,sizeof copy.presence);
    assert(len && sd_parse(config,len,&copy,&dirty) && copy.bba_force && copy.gamespy_off);
    assert(copy.presence.enabled && !strcmp(copy.presence.name,"Example") &&
        !strcmp(copy.presence.email_hash,"55502f40dc8b7c769880b10874abc9d0"));
    strcpy(form.dcnow,"0");strcpy(form.dcclear,"1");
    assert(web_submit(&form,dst,cap)==WEB_SAVE && !web->next.presence.enabled &&
        !web->next.presence.email_hash[0]);
    strcpy(form.ota,"1");assert(!web_submit(&form,dst,cap));
    strcpy(form.patch,"1");strcpy(form.patchhost,"192.0.2.9");
    memset(form.pair,'a',64);
    assert(!web_submit(&form,dst,cap) && strstr(dst,"VPN"));
    form.pair[0]=0;
    assert(web_submit(&form,dst,cap)==WEB_SAVE && web->next.ota && web->next.patch_ip[3]==9);
    web->mode=WEB_AP;strcpy(form.ssid,"New");strcpy(form.slot,"3");
    assert(!web_submit(&form,dst,cap));strcpy(form.password,"private-test");
    assert(web_submit(&form,dst,cap)==WEB_JOIN && web->slot==3 && web->next.debug);
    strcpy(form.action,"login");strcpy(form.pin,"0000");
    for(int i=0;i<5;i++)assert(web_submit(&form,dst,cap)==(i<4?0:WEB_STOP));
    assert(web_active(0,299999));
    assert(!web_active(0,300000) && !web_active(WEB_SAVE,1));
    web=NULL;
    puts("Verified browser pages, mode gates, shared save, code limit and timeouts");
}
static void ini(const char *fields){
    memset(card[0],0,sizeof card[0]);
    lengths[0]=snprintf((char*)card[0],2048,
        "network=static\r\naddress=192.0.2.98\r\nnetmask=255.255.255.0\r\ngateway=192.0.2.1\r\n"
        "dns=192.0.2.53\r\nafo=192.0.2.100\r\n%s",fields);
}
int main(void){
    ini("ssid=Test Lab\npassword=sample= # password \npairing_key=101112131415161718191a1b1c1d1e1f202122232425262728292a2b2c2d2e2f\ndebug=1\ndebug_host=192.0.2.2\npatches=0\n");
    fail=1;
    assert(sd_load() && strstr((char*)card[0],"sample"));
    fail=3;
    assert(sd_load() && lengths[1] && strstr((char*)card[0],"sample"));
    assert(!sd_load() && writes==4);
    assert(!strstr((char*)card[0],"sample") && !strstr((char*)card[0],"101112"));
    assert(settings.debug && !settings.patch && !settings.ota && settings.ip[3]==98);
    assert(!strcmp(settings.secret.pass,"sample= # password "));
    assert(!sd_load() && writes==4);
    wrong=1;assert(sd_load() && !settings.secret.pass[0]);wrong=0;
    card[1][50]^=1;assert(sd_load());card[1][50]^=1;
    ini("ssid=@\npassword=replaced\npairing_key=@\npatches=1\npatch_host=192.0.2.3\nota=1\n");
    assert(!sd_load() && writes==6 && !settings.debug && settings.patch && settings.ota);
    assert(!strcmp(settings.secret.pass,"replaced") && !strcmp(settings.secret.ssid,"Test Lab"));
    assert(!sd_load() && writes==6);
    card[2][70]^=1;assert(!sd_load() && !strcmp(settings.secret.pass,"sample= # password "));
    card[2][70]^=1;
    ini("ssid=@\npassword=@\npairing_key=@\npatches=1\npatch_host=192.0.2.4\n");
    assert(!sd_load() && !settings.debug && !settings.ota && settings.patch_ip[3]==4 && writes==6);
    ini("ssid=@\npassword=@\npairing_key=@\ndebug=1\n");
    assert(sd_load());
    ini("ssid=@\npassword=@\npairing_key=@\npatches=0\nota=1\n");
    assert(sd_load());
    ini("ssid=@\npassword=short\npairing_key=@\n");
    assert(sd_load());
    ini("ssid=@\npassword=@\npairing_key=@\ndebug=1\ndebug=0\n");
    assert(sd_load() && writes==6);
    sd_settings saved={0};
    strcpy(saved.secret.ssid,"Home + wifi");
    strcpy(saved.secret.pass,"test1234&=");
    sd_addr("192.0.2.98",saved.ip);sd_addr("255.255.255.0",saved.mask);
    sd_addr("192.0.2.1",saved.gw);sd_addr("192.0.2.2",saved.dns);sd_addr("192.0.2.3",saved.afo);
    saved.lan=1;
    assert(web_candidate(saved.ip,saved.dns,saved.mask,saved.gw));
    for(int i=0;i<256;i++){
        saved.ip[3]=i;
        assert(web_candidate(saved.ip,saved.dns,saved.mask,saved.gw)==(i>2 && i<255));
    }
    saved.ip[3]=98;
    saved.ip[2]=3;assert(!web_candidate(saved.ip,saved.dns,saved.mask,saved.gw));saved.ip[2]=2;
    memset(lengths,0,sizeof lengths);
    for(int i=0;i<2;i++){
        if(i){
            saved.secret.pairing[1]=99;
            saved.debug=saved.patch=saved.ota=1;saved.profiles=3;
            memcpy(saved.debug_ip,saved.dns,4);memcpy(saved.patch_ip,saved.dns,4);
        }
        lengths[0]=web_ini(sd_text,sizeof sd_text,&saved);
        assert(lengths[0] && !strstr(sd_text,"Home") && !strstr(sd_text,"test1234"));
        memcpy(card[0],sd_text,lengths[0]);
        uint8_t key[32];
        assert(!sd_import(key,&saved,lengths[0]));
        assert(!sd_load() && !memcmp(&saved,&settings,sizeof saved));
    }
    profiles(saved);
    pages(saved);
    sd_settings wired=saved;
    memset(wired.secret.ssid,0,33);memset(wired.secret.pass,0,65);
    int wlen=web_ini(sd_text,sizeof sd_text,&wired);
    uint8_t wkey[32];
    assert(!sd_import(wkey,&wired,wlen) && !settings.secret.ssid[0]);
    char buf[1024],*body;
    const char *fields="pin=2345&ssid=Home+%2B+wifi&password=test1234%26%3D&action=join";
    const char *host="192.168.4.1";
    int n=snprintf(buf,sizeof buf,"POST / HTTP/1.1\r\nHost: %s:80\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: %zu\r\n\r\n%s",host,strlen(fields),fields);
    char copy[1024];
    for(int i=0;i<n;i++){
        memcpy(copy,buf,i);
        assert(!web_request(copy,i,host,&body));
    }
    assert(web_request(buf,n,"192.168.4.2",&body)<0);
    assert(web_request(buf,n,host,&body)==2);
    web_fields f;
    assert(web_form(body,&f) && !strcmp(f.ssid,saved.secret.ssid) && !strcmp(f.password,saved.secret.pass));
    strcpy(buf,"action=save&bulk=768&bulkmax=1012&bulkapp=1&autold=0&github=1&priority=1&autoarm=0");
    assert(web_form(buf,&f) && !strcmp(f.bulk,"768") && !strcmp(f.bulkmax,"1012") && !strcmp(f.bulkapp,"1"));
    strcpy(buf,"action=save&bulkapp=1&bulkapp=0");assert(!web_form(buf,&f));
    strcpy(buf,"action=save&bulkmax=10120");assert(!web_form(buf,&f));
    strcpy(buf,"pin=11111111&action=test&ip=%00");assert(!web_form(buf,&f));
    strcpy(buf,"pin=11111111&action=test&ip=%");assert(!web_form(buf,&f));
    strcpy(buf,"pin=11111111&action=test&action=save");assert(!web_form(buf,&f));
    strcpy(buf,"GET / HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n");assert(web_request(buf,strlen(buf),host,&body)==1);
    strcpy(buf,"GET / HTTP/1.1\r\nHost: 192.168.4.1\r\nHost: local\r\n\r\n");assert(web_request(buf,strlen(buf),host,&body)<0);
    uint8_t b[600]={1,1,6},clients[4][6]={0};
    b[28]=4;memcpy(b+236,"\x63\x82\x53\x63\x35\x01\x01\xff",8);
    assert(!web_offer(b,242,clients));
    assert(web_offer(b,244,clients)==300 && b[19]==2 && b[242]==2);
    b[0]=1;b[242]=3;
    assert(web_offer(b,268,clients)==300 && b[19]==2 && b[242]==5);
    puts("Verified setup HTTP fragmentation, forms, DHCP replies, static addresses and masked vault round trips");
    puts("Verified import, masking, no-op, key mismatch, tampering, recovery, validation and independent toggles");
}
