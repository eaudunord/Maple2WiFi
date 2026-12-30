#pragma once
#include <stdio.h>
#include <stdlib.h>
#define SOURCE_COUNT 8
#define OFFICIAL_URL "https://raw.githubusercontent.com/eaudunord/Maple2WiFi/refs/heads/main/"
#define LOG_DEFAULT 16384u
typedef struct {
    char name[33],url[193],key[131];
    uint8_t enabled,automatic,official; // automatic bit 0, explicit permissions in bits 1..4

} source_item;
typedef struct {
    uint32_t count,log_kb;
    // Reuse the upper bytes of the old little-endian 0/1 logging flag.
    // Zero rank means last, so existing flash and backups retain SD fallback.
    uint8_t sd_log,sd_rank,sd_disabled,reserved;
    source_item items[SOURCE_COUNT];
} source_list;
typedef union {
    struct {uint8_t magic[8],digest[32];source_list list;} data;
    uint8_t raw[3328];
} source_page;
_Static_assert(sizeof(source_page)==3328,"source storage");
static source_list sources;
enum {ALLOW_PATCH=1,ALLOW_LOADER=2,ALLOW_FW=4};
static unsigned permissions(const source_item *s){
    return (s->automatic&16)?(s->automatic>>1)&7:7;
}
static int custom_updates(const source_item *s){return (s->automatic&48)==16 && s->key[0];}
static unsigned sd_position(void){
    return sources.sd_rank && sources.sd_rank<=sources.count ? sources.sd_rank-1u : sources.count;
}
static void refresh_official(void){
    for(unsigned i=0;i<sources.count;i++)
        if(sources.items[i].official)strcpy(sources.items[i].url,OFFICIAL_URL);
}
static void source_defaults(void){
    memset(&sources,0,sizeof sources);
    sources.count=1;sources.log_kb=LOG_DEFAULT;
    sources.items[0]=(source_item){.name="eaudunord GitHub",.url=OFFICIAL_URL,.enabled=1,.official=1};
}
typedef struct {char host[80];unsigned port,tls;const char *path;} source_url;
static int parse_url(const char *url,source_url *dst){
    dst->tls=!strncmp(url,"https://",8);
    if(!dst->tls && strncmp(url,"http://",7))return 0;
    const char *p=url+(dst->tls?8:7),*q=p;
    while(*q && strchr("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-",*q))q++;
    if(q==p || q-p>=sizeof dst->host)return 0;
    memcpy(dst->host,p,q-p);dst->host[q-p]=0;
    dst->port=dst->tls?443:80;
    if(*q==':'){
        q++;dst->port=0;
        while(*q>='0' && *q<='9'){
            dst->port=dst->port*10+(*q++-'0');
            if(dst->port>65535)return 0;
        }
    }
    if(!dst->port || *q!='/' || q[strlen(q)-1]!='/' || strstr(q,".."))return 0;
    dst->path=q;
    return strspn(q,"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ._~/-")==strlen(q);
}
static int sources_parse(source_list *out,char *text){
    memset(out,0,sizeof *out);
    char *end;
    unsigned long limit=strtoul(text,&end,10);
    if(limit<4 || limit>1048576 || *end!='|' || (end[1]!='0' && end[1]!='1') || end[2]!=';')return 0;
    out->log_kb=limit;out->sd_log=end[1]-'0';
    unsigned official=0,sd=0;
    for(char *p=end+3;*p;){
        if((p[0]=='0' || p[0]=='1') && !strncmp(p+1,"|@sd||;",7)){
            if(sd++)return 0;
            out->sd_rank=out->count+1;out->sd_disabled=*p=='0';p+=8;continue;
        }
        unsigned policy=0;
        if(*p=='!' || *p=='~'){
            if(p[1]<'0'||p[1]>'7')return 0;
            policy=(*p=='!'?16:48)+2*(p[1]-'0');p+=2;
        }
        if(out->count>=SOURCE_COUNT || (*p!='0' && *p!='1' && *p!='3') || p[1]!='|')return 0;
        source_item *s=out->items+out->count;
        s->enabled=(*p-'0')&1;s->automatic=policy|(*p=='3');
        if((s->automatic&1) && !(permissions(s)&ALLOW_FW))return 0;
        char *name=p+2,*url=strchr(name,'|');
        if(!url)return 0;
        *url++=0;
        char *key=strchr(url,'|');
        if(!key)return 0;
        *key++=0;
        p=strchr(key,';');if(!p)return 0;*p++=0;
        source_url endpoint;
        if(!strcmp(name,"@")){
            if(*url || *key || official++)return 0;
            strcpy(s->name,"eaudunord GitHub");strcpy(s->url,OFFICIAL_URL);s->official=1;
        }else{
            if(!*name || strlen(name)>32 || strlen(url)>192 || !parse_url(url,&endpoint) ||
               !strcmp(url,OFFICIAL_URL) || !strcmp(name,"eaudunord GitHub") || !strcmp(name,"SD card") || !strcmp(name,"@sd") ||
               (key[0] && (strlen(key)!=130 || strncmp(key,"04",2) ||
                strspn(key,"0123456789abcdef")!=130)))return 0;
            for(char *c=name;*c;c++)if((unsigned char)*c<32 || *c=='"' || *c=='\\' || *c==';')return 0;
            strcpy(s->name,name);strcpy(s->url,url);strcpy(s->key,key);
        }
        for(unsigned i=0;i<out->count;i++)if(!strcmp(out->items[i].url,s->url))return 0;
        out->count++;
    }
    return official==1 && sd==1;
}
static int next_source(unsigned i,int automatic){
    for(;i<sources.count;i++)if(sources.items[i].enabled &&
        (automatic ? (sources.items[i].automatic&1) && (permissions(&sources.items[i])&ALLOW_FW) : (permissions(&sources.items[i])&ALLOW_PATCH)))return i;
    return -1;
}
