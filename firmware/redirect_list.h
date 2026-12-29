#pragma once
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
// Parse only the bounded IPv4, port and transport syntax used by dnat.txt.
// All values are staged before publishing any changes to the forwarder.
static bool rule_decimal(const char **cursor,unsigned limit,unsigned *value){
    const char *p=*cursor;
    unsigned n=0;
    if(*p<'0'||*p>'9')return false;
    do{
        n=n*10+(*p++-'0');
        if(n>limit)return false;
    }while(*p>='0' && *p<='9');
    *value=n;*cursor=p;
    return true;
}
static void rule_ws(const char **p){
    while(**p==' ' || **p=='\t')(*p)++;
}
static bool rule_ipv4(const char **p,uint32_t *address){
    uint32_t a=0;
    for(unsigned j=0;j<4;j++){
        unsigned x;
        if(!rule_decimal(p,255,&x))return false;
        a=a*256+x;
        if(j!=3 && *(*p)++!='.')return false;
    }
    if(!(a>>24) || a>>24==127 || a>>24>=224 || a>>16==0xa9fe)return false;
    *address=a;
    return true;
}
static unsigned rule_text(char *data,unsigned n,redirect_rule *out){
    if(!n || n>4096 || data[n-1]!='\n' || memchr(data,0,n))return 0;
    unsigned count=0;
    char *line=data;
    while(line<data+n){
        char *end=memchr(line,'\n',data+n-line);
        *end=0;
        if(end>line && end[-1]=='\r')end[-1]=0;
        char *comment=strchr(line,'#');
        if(comment)*comment=0;
        const char *p=line;
        line=end+1;rule_ws(&p);
        if(!*p)continue;
        uint32_t from,to;
        unsigned port,proto=6;
        if(count>=COMPAT_MAX || !rule_ipv4(&p,&from))return 0;
        rule_ws(&p);
        if(!rule_ipv4(&p,&to) || from==to ||
           (to!=0x0ac80001u && (to>>24==10 || to>>16==0xc0a8 ||
             to>>20==0xac1 || to>>22==0x191)))return 0;
        rule_ws(&p);
        if(!rule_decimal(&p,65535,&port) || !port)return 0;
        if(*p && *p!=' ' && *p!='\t')return 0;
        rule_ws(&p);
        if(*p){
            if(!strncmp(p,"udp",3))proto=17;
            else if(strncmp(p,"tcp",3))return 0;
            p+=3;rule_ws(&p);if(*p)return 0;
        }
        for(unsigned i=0;i<count;i++)
            if(out[i].from==from && out[i].port==port && out[i].proto==proto)return 0;
        out[count++]=(redirect_rule){from,to,port,proto};
    }
    return count;
}
// Require an unambiguous HTTP/1.x 200 response with a complete fixed-size body.
// The caller provides one extra byte for the NUL terminator.
static unsigned rule_http(char *s,unsigned n,redirect_rule *out){
    if(n<16 || n>5632 || memchr(s,0,n))return 0;
    s[n]=0;
    if(strncmp(s,"HTTP/1.1 200 ",13) && strncmp(s,"HTTP/1.0 200 ",13))return 0;
    char *end=strstr(s,"\r\n\r\n");
    if(!end || end-s>1532)return 0;
    char *body=end+4;
    *end=0;
    unsigned size=0;
    for(char *p=s;*p;p++)if(*p>='A' && *p<='Z')*p+=32;
    if(strstr(s,"\r\ntransfer-encoding:") || strstr(s,"\r\ncontent-encoding:"))return 0;
    const char *p=strstr(s,"\r\ncontent-length:");
    if(!p)return 0;
    p+=17;rule_ws(&p);
    if(!rule_decimal(&p,4096,&size))return 0;
    rule_ws(&p);
    if((*p && strncmp(p,"\r\n",2)) || strstr(p,"\r\ncontent-length:") || size!=s+n-body)return 0;
    return rule_text(body,size,out);
}
