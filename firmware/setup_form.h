#pragma once
#include <stdio.h>
#include "sd_settings.h"

#define WEB_OCTETS(x) (x)[0],(x)[1],(x)[2],(x)[3]
#define WEB_IP "%u.%u.%u.%u"
// Only masked settings leave RAM. Reuse the boot importer's vault checks.
static int web_ini(char *out,size_t capacity,const sd_settings *c){
    int n=snprintf(out,capacity,"ssid=@\npassword=@\npairing_key=%s\nnetwork=%s\n"
        "address=" WEB_IP "\nnetmask=" WEB_IP "\ngateway=" WEB_IP "\ndns=" WEB_IP
        "\nafo=" WEB_IP "\ndebug=%u\ndebug_host=" WEB_IP "\npatches=%u\npatch_host=" WEB_IP
        "\nota=%u\nvpn_profiles=%u\n%s%s%s",sd_paired(&c->secret)?"@":"",
        c->lan==1?"static":c->lan==2?"upnp":"dhcp",WEB_OCTETS(c->ip),WEB_OCTETS(c->mask),
        WEB_OCTETS(c->gw),WEB_OCTETS(c->dns),WEB_OCTETS(c->afo),c->debug,
        WEB_OCTETS(c->debug_ip),c->patch,WEB_OCTETS(c->patch_ip),c->ota,c->profiles,c->gamespy_off?"gamespy_fix=0\n":"",c->bba_force?"bba_force=1\n":"",c->secret.ssid[0]?"":"wired_only=1\n");
    if(n<=0 || (size_t)n>=capacity)return 0;
    if(c->presence.enabled || c->presence.name[0] || c->presence.email_hash[0]){
        int extra=snprintf(out+n,capacity-n,"dcnow=%u\ndcnow_name=%s\ndcnow_email_hash=%s\n",
            c->presence.enabled,c->presence.name,c->presence.email_hash);
        if(extra<=0 || (size_t)extra>=capacity-n)return 0;
        n+=extra;
    }
    return n;
}
static int web_candidate(const uint8_t *ip,const uint8_t *lease,const uint8_t *mask,const uint8_t *gw){
    uint32_t a=sd_num(ip),h=~sd_num(mask),b=sd_num(gw);
    return sd_unicast(ip) && sd_unicast(gw) && h>=3 && h!=UINT32_MAX && !(h&(h+1)) &&
        !((a^b)&~h) && !((a^sd_num(lease))&~h) && a!=b && a!=sd_num(lease) &&
        (a&h) && (a&h)!=h && (b&h) && (b&h)!=h;
}
static int web_decode(char *out,size_t cap,const char *s){
    while(*s){
        unsigned char c=*s++;
        if(c=='+')c=' ';
        else if(c=='%'){
            int a=sd_hex(*s);
            if(a<0 || sd_hex(s[1])<0)return 0;
            c=16*a+sd_hex(s[1]);s+=2;
        }
        if(c<32 || c==127 || cap<=1)return 0;
        *out++=c;cap--;
    }
    *out=0;return 1;
}
typedef struct {
    char prefs[3000],consent[9];
    char bulk[5],bulkmax[5],bulkapp[2];
    char autold[2],github[2],priority[2],autoarm[2];
    char pin[5],ssid[33],password[65],action[12],ip[16],slot[2];
    char token[33],lan[2],dns[16],afo[16],debug[2],debughost[16],patch[2],
        patchhost[16],ota[2],dual[2],pair[65],bba[2],gamespy[2],dcnow[2],dcname[33],dcemail[255],dcclear[2];
} web_fields;
static int web_form(char *s,web_fields *f){
    unsigned seen=0;
    memset(f,0,sizeof *f);
    while(s){
        char *tail=strchr(s,'&');
        if(tail)*tail++=0;
        char *eq=strchr(s,'=');
        if(!eq)return 0;
        *eq++=0;
#define FIELD(k) {#k,f->k,sizeof f->k}
        struct {const char *name;char *dst;size_t n;} fields[]={
            FIELD(pin),FIELD(ssid),FIELD(password),FIELD(action),FIELD(ip),FIELD(slot),
            FIELD(token),FIELD(lan),FIELD(dns),FIELD(afo),FIELD(debug),FIELD(debughost),
            FIELD(patch),FIELD(patchhost),FIELD(ota),FIELD(dual),FIELD(pair),FIELD(bba),FIELD(gamespy),FIELD(dcnow),FIELD(dcname),FIELD(dcemail),FIELD(dcclear),FIELD(github),FIELD(priority),FIELD(autoarm),FIELD(autold),
            FIELD(bulk),FIELD(bulkmax),FIELD(bulkapp),FIELD(prefs),FIELD(consent)};
        _Static_assert(sizeof fields/sizeof *fields<=32,"form field mask");
#undef FIELD
        unsigned i=0,count=sizeof fields/sizeof *fields;
        while(i<count && strcmp(fields[i].name,s))i++;
        if(i==count || (seen&(1u<<i)) || !web_decode(fields[i].dst,fields[i].n,eq))return 0;
        seen|=1u<<i;s=tail;
    }
    return f->action[0]!=0;
}
// 0 incomplete, 1 page, 2 form, 4 firmware, 5 main script, 6 settings script, 7 source wizard, -1 malformed. Single request per connection.
#include <strings.h>
static int web_request(char *buf,unsigned n,const char *host,char **body){
    // An updater POST can contain zeros in its body, never in its headers.
    buf[n]=0;
    char *end=strstr(buf,"\r\n\r\n");
    if(!end)return memchr(buf,0,n)?-1:0;
    int extra=!strncmp(buf,"GET /ui2.js HTTP/1.",19);
    int trust=!strncmp(buf,"GET /ui3.js HTTP/1.",19);
    int script=trust||extra||!strncmp(buf,"GET /app.js HTTP/1.",19);
    int stock=0;
#ifdef M2W_DUAL_BOOT
    stock=!strncmp(buf,"POST /stock HTTP/1.",19);
#endif
    int post=stock?!strncmp(buf,"POST ",5):!strncmp(buf,"POST / HTTP/1.",14);
    if(!script && !stock && !post && strncmp(buf,"GET / HTTP/1.",13))return -1;
    char *p=buf+13+post+5*stock+6*script;
    if((*p!='1' && *p!='0') || p[1]!='\r' || p[2]!='\n')return -1;
    p+=3;
    int found=0,len=-1,type=0;
    while(p<end){
        char *next=strstr(p,"\r\n"),*eq=memchr(p,':',next-p);
        if(!eq || eq==p || eq[-1]<=' ')return -1;
        char *v=eq+1;
        while(v<next && *v==' ')v++;
        int size=next-v;
#define WEB_IS(name) (eq-p==sizeof(name)-1 && !strncasecmp(p,name,sizeof(name)-1))
        if(WEB_IS("Host")){
            if(size>=3 && !memcmp(next-3,":80",3))size-=3;
            if(found++ || size!=(int)strlen(host) || memcmp(v,host,size))return -1;
        }else if(WEB_IS("Content-Length")){
            if(len!=-1 || size<1 || size>4)return -1;
            len=0;
            while(v<next){
                if(*v<'0'||*v>'9')return -1;
                len=len*10+*v++-'0';
            }
        }else if(WEB_IS("Transfer-Encoding"))return -1;
        else if(WEB_IS("Content-Type")){
            if(type++)return -1;
            if(stock){
                if(size!=24 || strncasecmp(v,"application/octet-stream",24))return -1;
            }else if(size!=33 || strncasecmp(v,"application/x-www-form-urlencoded",33))return -1;
        }
#undef WEB_IS
        p=next+2;
    }
    if(!found || (post && (len<=0 || !type)))return -1;
    *body=end+4;
    int have=n-(*body-buf);
    if(!stock && memchr(*body,0,have))return -1;
    if(!post)return !have && len<=0?(script?(trust?7:extra?6:5):1):-1;
    return have<len?0:have==len?(stock?4:2):-1;
}
