#pragma once
// Included after feed_body so the parser and its host tests use the same sinks.
static int feed_line(void){
    source_http *h=&gh.http;
    char *s=h->line;
    if(h->phase==H_STATUS){
        if((strncmp(s,"HTTP/1.1 ",9) && strncmp(s,"HTTP/1.0 ",9)) ||
           strlen(s)<12 || (s[12] && s[12]!=' '))return feed_failure("Invalid HTTP status");
        s[12]=0;
        if(!http_number(s+9,10,&h->status))return feed_failure("Invalid HTTP code");
        if(h->status==100 || h->status==102 || h->status==103){
            h->phase=H_FIELDS;return 1;
        }
        if(h->status!=200 && !http_moved(h->status)){
            static char msg[24];
            snprintf(msg,sizeof msg,"HTTP status %u",h->status);
            return feed_failure(msg);
        }
        h->phase=H_FIELDS;return 1;
    }
    if(h->phase==H_SIZE){
        if(!http_number(s,16,&h->remaining))return feed_failure("Invalid HTTP chunk size");
        h->phase=h->remaining?H_DATA:H_TRAILER;return 1;
    }
    if(!*s){
        if(h->phase==H_TRAILER){h->phase=H_DONE;return 1;}
        if(h->status<200){h->phase=H_STATUS;return 1;}
        if(http_moved(h->status)){
            if(!*h->location)return feed_failure("Missing redirect URL");
            h->phase=H_MOVE;return 1;
        }
        if(h->chunked && h->sized)return feed_failure("Conflicting HTTP framing");
        if(h->sized && gh.job==FEED_FW && h->remaining!=fw_target.size)
            return feed_failure("HTTP length differs from signed size");
        gh.headers=1;
        h->phase=h->chunked?H_SIZE:!h->sized?H_CLOSE:h->remaining?H_FIXED:H_DONE;
        return 1;
    }
    char *v=strchr(s,':');
    if(!v || v==s || s+strcspn(s," \t")<v)return feed_failure("Invalid HTTP field");
    *v++=0;
    v+=strspn(v," \t");
    char *end=v+strlen(v);
    while(end>v && (end[-1]==' ' || end[-1]=='\t'))*--end=0;
    if(h->phase==H_TRAILER){
        if(!strcasecmp(s,"Content-Length") || !strcasecmp(s,"Transfer-Encoding"))
            return feed_failure("Invalid HTTP trailer");
        return 1;
    }
    if(h->status<200)return 1;
    if(http_moved(h->status)){
        if(!strcasecmp(s,"Location")){
            if(*h->location || !*v || strlen(v)>=sizeof h->location)return feed_failure("Invalid redirect URL");
            strcpy(h->location,v);
        }
        return 1;
    }
    if(!strcasecmp(s,"Content-Length")){
        if(h->sized || !http_number(v,10,&h->remaining))return feed_failure("Invalid Content-Length");
        h->sized=true;
    }else if(!strcasecmp(s,"Transfer-Encoding")){
        if(h->chunked || strcasecmp(v,"chunked"))return feed_failure("Unsupported Transfer-Encoding");
        h->chunked=true;
    }else if(!strcasecmp(s,"Content-Encoding") && strcasecmp(v,"identity")){
        return feed_failure("Disable HTTP compression on source");
    }
    return 1;
}
static int feed_data(const uint8_t *p,unsigned len){
    source_http *h=&gh.http;
    while(len){
        if(h->phase==H_MOVE)return 1; // discard redirect body
        if(h->phase==H_DONE)return feed_failure("Extra HTTP body bytes");
        if(h->phase==H_CLOSE)return feed_body(p,len);
        if(h->phase==H_FIXED || h->phase==H_DATA){
            unsigned n=len<h->remaining?len:h->remaining;
            if(!feed_body(p,n))return 0;
            h->remaining-=n;p+=n;len-=n;
            if(!h->remaining)h->phase=h->phase==H_FIXED?H_DONE:H_CR;
            continue;
        }
        unsigned c=*p++;len--;
        if(h->phase==H_CR || h->phase==H_LF){
            if(c!=(h->phase==H_CR?'\r':'\n'))return feed_failure("Invalid HTTP chunk ending");
            h->phase=h->phase==H_CR?H_LF:H_SIZE;continue;
        }
        if(h->phase!=H_SIZE && ++h->metadata>16384)return feed_failure("HTTP headers exceed 16 KiB");
        if(h->cr){
            if(c!='\n')return feed_failure("Invalid HTTP line ending");
            h->line[h->n]=0;h->n=0;h->cr=false;
            if(!feed_line())return 0;
        }else if(c=='\r')h->cr=true;
        else{
            if((c<32 && c!='\t') || c==127 || h->n>=sizeof h->line-1)
                return feed_failure("Invalid or long HTTP line");
            h->line[h->n++]=c;
        }
    }
    return 1;
}
static int feed_finished(void){
    return gh.http.phase==H_DONE || (gh.http.phase==H_CLOSE && gh.eof);
}
// Keep the original source, signing policy, job and timeout across hops.
static int feed_redirect(void){
    if(++gh.hops>3)return feed_failure("Too many HTTP redirects");
    char *url=gh.http.location;
    url[strcspn(url,"#")]=0;
    if(!*url || !strncmp(url,"//",2))return feed_failure("Invalid redirect URL");
    for(char *p=url;*p;p++)if((unsigned char)*p<=32 || (unsigned char)*p>=127 || *p=='\\')
        return feed_failure("Invalid redirect URL");
    if(!strncmp(url,"https://",8) || !strncmp(url,"http://",7)){
        char *path=strchr(strstr(url,"://")+3,'/');
        if(!path)return feed_failure("Redirect requires a path");
        char save=path[1];path[1]=0;
        source_url next={0};
        int valid=parse_url(url,&next);
        path[1]=save;
        if(!valid || next.tls!=gh.endpoint.tls ||
           (!next.tls && (strcasecmp(next.host,gh.endpoint.host) || next.port!=gh.endpoint.port)))
            return feed_failure("Redirect outside source policy");
        gh.endpoint=next;gh.endpoint.path=NULL;
        url=path;
    }else if(url[strcspn(url,":/?")]==':')return feed_failure("Unsupported redirect scheme");
    size_t prefix=0;
    if(*url!='/'){
        prefix=strcspn(gh.target,"?");
        if(*url!='?'){
            while(prefix && gh.target[prefix-1]!='/')prefix--;
            while(!strncmp(url,"../",3) || !strncmp(url,"./",2)){
                if(url[1]=='.'){
                    if(prefix>1)prefix--;
                    while(prefix && gh.target[prefix-1]!='/')prefix--;
                    url+=3;
                }else url+=2;
            }
        }
    }
    if(prefix+strlen(url)>=sizeof gh.target)return feed_failure("Redirect path too long");
    strcpy(gh.target+prefix,url);
    memset(&gh.http,0,sizeof gh.http);
    return 1;
}
