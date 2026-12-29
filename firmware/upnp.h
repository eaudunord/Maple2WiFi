// Small, asynchronous UPnP IGD client for the active game. No wildcard ports, permanent
// mappings, deletes, or redirects. Only use HTTP on the DHCP gateway itself.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/def.h"

enum igd_phase { IG_IDLE,IG_DISCOVER,IG_DESCRIBE,IG_CHECK,IG_ADD,IG_VERIFY,
                 IG_MAPPED,IG_EXISTING,IG_CONFLICT,IG_MANUAL };
static struct {
    enum igd_phase phase;
    struct udp_pcb *udp;
    struct tcp_pcb *tcp;
    ip_addr_t gateway,local,target;
    char host[16],address[16],path[256],service[80],owner[40];
    char response[24576],request[1792],body[1200];
    uint16_t port;
    unsigned used,request_len;
    uint32_t started,wait;
    bool found,done,error,ours;
} ig;

static unsigned ig_port=7980;
static const char *ig_protocol="UDP";
static const char *igd_status(void){
    static char text[32];
    const char *label=ig.phase==IG_MAPPED?"OK":ig.phase==IG_EXISTING?"SET":
        ig.phase==IG_CONFLICT?"CONFLICT":ig.phase==IG_MANUAL?"MANUAL":"CHECK";
    snprintf(text,sizeof text,"%s %s %u",label,ig_protocol,ig_port);
    return text;
}

static bool ig_url(const char *url){
    unsigned port=80;
    if(!strncmp(url,"http://",7)){
        url+=7;
        size_t len=strlen(ig.host);
        if(strncmp(url,ig.host,len))return false;
        url+=len;
        if(*url==':'){
            char *end;
            if(url[1]<'0' || url[1]>'9')return false;
            unsigned long v=strtoul(url+1,&end,10);
            if(!v || v>65535)return false;
            port=(unsigned)v;
            url=end;
        }
    }else port=ig.port;
    if(!port || *url!='/' || url[1]=='/' || strlen(url)>=sizeof(ig.path))return false;
    for(const unsigned char *c=(const unsigned char*)url;*c;c++)
        if(*c<=32 || *c>=127)return false;
    strcpy(ig.path,url);
    ig.port=port;
    return true;
}

static bool ig_field(const char *xml,const char *tag,char *value,size_t cap){
    char open[48],close[48];
    snprintf(open,sizeof(open),"<%s>",tag);
    snprintf(close,sizeof(close),"</%s>",tag);
    const char *a=strstr(xml,open);
    if(!a)return false;
    a+=strlen(open);
    const char *b=strstr(a,close);
    if(!b || strstr(b,open))return false;
    while(a<b && (unsigned char)*a<=32)a++;
    while(b>a && (unsigned char)b[-1]<=32)b--;
    if(b<=a || (size_t)(b-a)>=cap)return false;
    memcpy(value,a,b-a);
    value[b-a]=0;
    return true;
}
static bool ig_service(char *xml){
    static const char *types[]={
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANIPConnection:2",
        "urn:schemas-upnp-org:service:WANPPPConnection:1"
    };
    char path[256];
    while((xml=strstr(xml,"<service>"))){
        char *end=strstr(xml,"</service>");
        if(!end)return false;
        *end=0;
        if(ig_field(xml,"serviceType",ig.service,sizeof(ig.service)) &&
           ig_field(xml,"controlURL",path,sizeof(path))){
            for(unsigned i=0;i<sizeof(types)/sizeof(types[0]);i++)
                if(!strcmp(ig.service,types[i]) && ig_url(path))return true;
        }
        xml=end+10;
    }
    return false;
}

static void ig_discovered(void *arg,struct udp_pcb *pcb,struct pbuf *p,
                          const ip_addr_t *from,u16_t port){
    if(!ig.found && ip_addr_cmp(from,&ig.gateway) && p->tot_len<2048){
        char *s=ig.response;
        s[pbuf_copy_partial(p,s,p->tot_len,0)]=0;
        if(!strncmp(s,"HTTP/1.1 200 ",13)){
            while((s=strstr(s,"\r\n"))){
                s+=2;
                if(lwip_strnicmp(s,"location:",9))continue;
                s+=9;
                while(*s==' '||*s=='\t')s++;
                char *end=strstr(s,"\r\n");
                if(end){
                    *end=0;
                    if(!strncmp(s,"http://",7))ig.found=ig_url(s);
                }
                break;
            }
        }
    }
    pbuf_free(p);
}
static bool ig_search(struct netif *wifi){
    static const char query[]="M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\nMX: 2\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    ig.udp=udp_new();
    if(!ig.udp || udp_bind(ig.udp,&ig.local,0)!=ERR_OK)return false;
    udp_recv(ig.udp,ig_discovered,NULL);
    ip_addr_t multicast;
    IP4_ADDR(&multicast,239,255,255,250);
    struct pbuf *p=pbuf_alloc(PBUF_TRANSPORT,sizeof(query)-1,PBUF_RAM);
    if(!p)return false;
    memcpy(p->payload,query,sizeof(query)-1);
    err_t result=udp_sendto_if(ig.udp,p,&multicast,1900,wifi);
    pbuf_free(p);
    return result==ERR_OK;
}

static void ig_release(void){
    if(ig.udp){udp_remove(ig.udp);ig.udp=NULL;}
    if(ig.tcp){
        tcp_err(ig.tcp,NULL);tcp_recv(ig.tcp,NULL);
        if(!ig.done || tcp_close(ig.tcp)!=ERR_OK)tcp_abort(ig.tcp);
        ig.tcp=NULL;
    }
}
static void ig_lost(void *arg,err_t err){
    ig.tcp=NULL;
    ig.error=true;
}
static err_t ig_recv(void *arg,struct tcp_pcb *t,struct pbuf *p,err_t err){
    if(!p){ig.done=true;return ERR_OK;}
    if(ig.used+p->tot_len>=sizeof(ig.response))ig.error=true;
    else{
        ig.used+=pbuf_copy_partial(p,ig.response+ig.used,p->tot_len,0);
        ig.response[ig.used]=0;
    }
    tcp_recved(t,p->tot_len);
    pbuf_free(p);
    return ERR_OK;
}
static err_t ig_connected(void *arg,struct tcp_pcb *t,err_t err){
    if(tcp_write(t,ig.request,ig.request_len,TCP_WRITE_FLAG_COPY)!=ERR_OK)ig.error=true;
    else tcp_output(t);
    return ERR_OK;
}

static bool ig_request(void){
    int n;
    if(ig.phase==IG_DESCRIBE){
        n=snprintf(ig.request,sizeof(ig.request),
            "GET %s HTTP/1.0\r\nHost: %s:%u\r\nConnection: close\r\n\r\n",
            ig.path,ig.host,(unsigned)ig.port);
    }else{
        bool add=ig.phase==IG_ADD;
        const char *action=add?"AddPortMapping":"GetSpecificPortMappingEntry";
        char extra[384]="";
        if(add)snprintf(extra,sizeof(extra),
            "<NewInternalPort>%u</NewInternalPort><NewInternalClient>%s</NewInternalClient>"
            "<NewEnabled>1</NewEnabled><NewPortMappingDescription>%s</NewPortMappingDescription>"
            "<NewLeaseDuration>600</NewLeaseDuration>",ig_port,ig.address,ig.owner);
        int len=snprintf(ig.body,sizeof(ig.body),
            "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
            "<u:%s xmlns:u=\"%s\"><NewRemoteHost></NewRemoteHost>"
            "<NewExternalPort>%u</NewExternalPort><NewProtocol>%s</NewProtocol>"
            "%s</u:%s></s:Body></s:Envelope>",action,ig.service,ig_port,ig_protocol,extra,action);
        if(len<=0 || (size_t)len>=sizeof(ig.body))return false;
        n=snprintf(ig.request,sizeof(ig.request),
            "POST %s HTTP/1.0\r\nHost: %s:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
            "SOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
            ig.path,ig.host,(unsigned)ig.port,ig.service,action,len,ig.body);
    }
    if(n<=0 || (size_t)n>=sizeof(ig.request))return false;
    ig.request_len=n;
    return true;
}

static void ig_enter(enum igd_phase phase,uint32_t wait){
    ig_release();
    ig.phase=phase;
    ig.started=sys_now();
    ig.wait=wait;
    ig.used=0;
    ig.response[0]=0;
    ig.done=ig.error=false;
    if(phase>=IG_DESCRIBE && phase<=IG_VERIFY){
        ig.tcp=tcp_new();
        if(!ig.tcp || !ig_request()){ig.error=true;return;}
        tcp_recv(ig.tcp,ig_recv);tcp_err(ig.tcp,ig_lost);
        if(tcp_connect(ig.tcp,&ig.gateway,ig.port,ig_connected)!=ERR_OK)ig.error=true;
    }
}
static void ig_result(void){
    char *body=strstr(ig.response,"\r\n\r\n");
    bool ok=!strncmp(ig.response,"HTTP/1.1 200 ",13) || !strncmp(ig.response,"HTTP/1.0 200 ",13);
    if(!body || strlen(ig.response)!=ig.used)goto manual;
    body+=4;
    if(!ok){
        char code[12];
        if((strncmp(ig.response,"HTTP/1.1 500 ",13) && strncmp(ig.response,"HTTP/1.0 500 ",13))
           || !strstr(body,"<UPnPError") || !strstr(body,"</UPnPError>")
           || !ig_field(body,"errorCode",code,sizeof(code)))goto manual;
        // No mutation unless the gateway explicitly reports an absent entry.
        if(ig.phase==IG_CHECK && !strcmp(code,"714")){
            ig_enter(IG_ADD,5000);return;
        }
        if(!strcmp(code,"718") || !strcmp(code,"729")){
            ig_enter(IG_CONFLICT,0);return;
        }
        goto manual;
    }
    if(ig.phase==IG_DESCRIBE){
        if(!ig_service(body))goto manual;
        ig_enter(IG_CHECK,5000);return;
    }
    if(ig.phase==IG_ADD){
        if(!strstr(body,"AddPortMappingResponse"))goto manual;
        ig.ours=true;
        ig_enter(IG_VERIFY,5000);return;
    }
    char client[16],port[8],enabled[8],description[48],duration[12];
    if(!strstr(body,"GetSpecificPortMappingEntryResponse") ||
       !ig_field(body,"NewInternalClient",client,sizeof(client)) ||
       !ig_field(body,"NewInternalPort",port,sizeof(port)) ||
       !ig_field(body,"NewEnabled",enabled,sizeof(enabled)))goto manual;
    char expected[8];snprintf(expected,sizeof expected,"%u",ig_port);
    if(strcmp(client,ig.address) || strcmp(port,expected) || strcmp(enabled,"1")){
        ig_enter(IG_CONFLICT,0);return;
    }
    if(!ig.ours || !ig_field(body,"NewPortMappingDescription",description,sizeof(description)) ||
       strcmp(description,ig.owner) || !ig_field(body,"NewLeaseDuration",duration,sizeof(duration))){
        ig_enter(IG_EXISTING,60000);return;
    }
    char *end;
    unsigned long seconds=strtoul(duration,&end,10);
    if(*end || seconds<10 || seconds>604800)goto manual;
    if(ig.phase==IG_CHECK){ig_enter(IG_ADD,5000);return;}
    ig_enter(IG_MAPPED,seconds>600?300000u:seconds*500u);
    return;
manual:
    ig_enter(IG_MANUAL,0);
}

static void ig_poll(struct netif *wifi,bool needed){
    if(!needed || !wifi ||
#ifdef M2W_SPLIT
       !ip_addr_cmp(&ig.target,&game_ip) ||
#endif
       !ip_addr_cmp(&ig.gateway,netif_ip4_gw(wifi)) ||
       !ip_addr_cmp(&ig.local,netif_ip4_addr(wifi))){
        if(ig.phase!=IG_IDLE){
            ig_release();
            ig.phase=IG_IDLE;
        }
        if(!needed || !wifi)return;
    }
    if(ig.phase==IG_IDLE){
        ig.gateway=*netif_ip4_gw(wifi);
        ig.local=*netif_ip4_addr(wifi);
        ip4addr_ntoa_r(&ig.gateway,ig.host,sizeof(ig.host));
#ifdef M2W_SPLIT
        ig.target=game_ip;
        ip4addr_ntoa_r(&ig.target,ig.address,sizeof(ig.address));
#else
        ip4addr_ntoa_r(&ig.local,ig.address,sizeof(ig.address));
#endif
        snprintf(ig.owner,sizeof(ig.owner),"Maple2WiFi-%lu",(unsigned long)sys_now());
        ig.ours=ig.found=false;
        ig_enter(IG_DISCOVER,4500);
        if(ip_addr_isany(&ig.gateway) || !ig_search(wifi))ig_enter(IG_MANUAL,0);
        return;
    }
    uint32_t elapsed=sys_now()-ig.started;
    if(ig.error){ig_enter(IG_MANUAL,0);return;}
    if(ig.phase==IG_DISCOVER && ig.found){ig_enter(IG_DESCRIBE,5000);return;}
    if(ig.done){ig_result();return;}
    if(ig.wait && elapsed>=ig.wait){
        if(ig.phase==IG_MAPPED || ig.phase==IG_EXISTING)ig_enter(IG_CHECK,5000);
        else ig_enter(IG_MANUAL,0);
    }
}
