// Passive PPPoS diagnostics, owned by core 0. Do not copy IP or authentication
// payloads into log records. Frames can span multiple serial writes.
#pragma once
typedef struct {
    unsigned bytes,len,escape,frames;
    uint8_t prefix[48];
} TraceStream;
static struct {
    TraceStream stream[2];
    unsigned queued;
    struct TraceRecord {
        uint32_t ms;
        unsigned session,dir,proto,code,id,len,n;
        uint8_t options[32];
    } records[20];
} negotiation;
static void trace_frame(TraceStream *s,unsigned dir){
    uint8_t *p=s->prefix;
    unsigned at=s->len>=2 && p[0]==255 && p[1]==3?2:0;
    if(s->len<at+8)return;
    unsigned proto=256u*p[at]+p[at+1];
    if(proto!=0xc021 && proto!=0x8021 && proto!=0xc023 && proto!=0xc223)return;
    s->frames++;
    unsigned len=256u*p[at+4]+p[at+5];
    if(negotiation.queued>=20){dbg.lost++;return;}
    struct TraceRecord *r=&negotiation.records[negotiation.queued++];
    *r=(struct TraceRecord){.ms=sys_now(),.session=active,.dir=dir,.proto=proto,
        .code=p[at+2],.id=p[at+3],.len=len};
    if((proto==0xc021 || proto==0x8021) && r->code>=1 && r->code<=4 &&
       len>=4 && len+at+4==s->len){
        r->n=len-4>32?32:len-4;
        memcpy(r->options,p+at+6,r->n);
    }
}
static void trace_serial(unsigned dir,const uint8_t *p,unsigned n){
    if((!log_card && ip_addr_isany(&dbg.host)) || network_up)return;
    TraceStream *s=&negotiation.stream[dir];
    s->bytes+=n;
    while(n--){
        uint8_t c=*p++;
        if(c==0x7e){
            if(!s->escape)trace_frame(s,dir);
            s->escape=s->len=0;
            memset(s->prefix,0,sizeof s->prefix);
        }else if(c==0x7d)s->escape=1;
        else{
            if(s->escape)c^=32;
            s->escape=0;
            if(s->len<sizeof s->prefix)s->prefix[s->len]=c;
            if(s->len<65536)s->len++;
        }
    }
}
static int trace_lines(int len){
    static const char hex[]="0123456789abcdef";
    unsigned i=0;
    while(i<negotiation.queued && sizeof(dbg.msg)-len>=210){
        const struct TraceRecord *r=&negotiation.records[i++];
        len+=snprintf(dbg.msg+len,sizeof(dbg.msg)-len,
            "%lu PPP_CTL session=%u %s %s code=%u id=%u len=%u options=",
            (unsigned long)r->ms,r->session,r->dir?"PICO>DC":"DC>PICO",
            r->proto==0xc021?"LCP":r->proto==0x8021?"IPCP":r->proto==0xc023?"PAP":"CHAP",
            r->code,r->id,r->len);
        for(unsigned j=0;j<r->n;j++){
            dbg.msg[len++]=hex[r->options[j]>>4];
            dbg.msg[len++]=hex[r->options[j]&15];
        }
        dbg.msg[len++]='\n';
    }
    negotiation.queued-=i;
    if(i)memmove(negotiation.records,negotiation.records+i,
                 negotiation.queued*sizeof(negotiation.records[0]));
    return len;
}
