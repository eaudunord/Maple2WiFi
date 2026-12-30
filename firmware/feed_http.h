// Incremental HTTP/1.x response framing for signed source downloads.
// Only decoded entity bytes reach the existing size and signature checks.
#pragma once
#include <strings.h>
enum http_phase { H_STATUS,H_FIELDS,H_CLOSE,H_FIXED,H_SIZE,H_DATA,H_CR,H_LF,H_TRAILER,H_DONE,H_MOVE };
typedef struct {
    enum http_phase phase;
    unsigned status,remaining,metadata,n;
    bool sized,chunked,cr;
    char line[2049],location[1025];
} source_http;
static int http_number(const char *s,unsigned base,unsigned *out){
    unsigned n=0,digits=0;
    for(;*s;s++){
        unsigned v;
        if(*s>='0' && *s<='9')v=*s-'0';
        else if(base==16 && (*s|32)>='a' && (*s|32)<='f')v=(*s|32)-'a'+10;
        else break;
        if(n>(UINT32_MAX-v)/base)return 0;
        n=n*base+v;digits++;
    }
    *out=n;
    return digits && (!*s || (base==16 && *s==';'));
}
static int http_moved(unsigned code){
    return code==301 || code==302 || code==303 || code==307 || code==308;
}
