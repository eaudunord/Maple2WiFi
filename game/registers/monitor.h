// Diagnostics only. Observe native transfers without changing buffers,
// lengths, completion flags or the original DTE entry points.
static volatile U progress,beat,got,put_count;
static void mark(U step){if(progress<step)progress=step;}
#ifdef AT_TRACE
// Diagnostic image only. The high bit identifies modem-to-game bytes.
// Retain the first 256 ASCII bytes, never wrap into the data session.
static volatile B at_data[256];
static volatile U at_len,at_stop;
static U prefix;
static void observe_at(U *t,U *p,U dir){
    if(!p || at_stop || (!dir && phase))return;
    for(U i=0;i<p[0];i++){
        B c=((B*)t[0])[i];
        if(c>127 || c==126 || (c<32 && c!=13 && c!=10 && c!=8 && c!=9)){
            at_stop=3;break;
        }
        if(at_len==sizeof(at_data)){at_stop=2;break;}
        at_data[at_len]=c|dir;
        at_len++;
        at_changed=trace[0];
        if(dir){
            if(prefix==7){
                if(c=='\n'){at_stop=1;break;}
            }else prefix=c=="CONNECT"[prefix]?prefix+1:(c=='C');
        }
    }
}
#endif
U *watch_get(U *t){
    U *p=((U*(*)(U*))0x0c1f4516)(t);
    #ifdef AT_TRACE
    observe_at(t,p,0);
    #endif
    if(!phase && p){
        got+=p[0];
        mark(3);
        for(U i=0;i<p[0];i++){
            B c=((B*)t[0])[i];
            mark(c=='D'?7:c=='M'?6:4);
        }
    }
    return p;
}
U *watch_put(U *t){
    U *p=((U*(*)(U*))0x0c1f4550)(t);
    #ifdef AT_TRACE
    observe_at(t,p,128);
    #endif
    if(!phase && p)put_count+=p[0];
    if(!phase && p)
        for(U i=0;i<p[0];i++)
            if(((B*)t[0])[i]=='K')mark(5);
    return p;
}
#ifdef TELEMETRY
// The base frame contains counters only. AT_TRACE adds a separate trace block.
static void monitor_frame(volatile U *d,U swap){
    U errors=!!trace[14]|(!!trace[15]<<1)|(!!trace[30]<<2)|(!!trace[31]<<3);
#ifdef AT_TRACE
#ifdef DSP_WINDOW
    errors|=dsp_flags;
#endif
    // Dedicated receive cache line. Never replace a pending serial reply.
    U off=(trace[0]<<2)&192;
    d[0]=0x80030017;d[1]=(U)(dma+64)&0xfffffff;
    d[2]=order(0x17c0e080,swap);
    d[3]=order(0x41464f31,swap);
    d[4]=order(0x05540001,swap);
    d[9]=order((at_len<<16)|(at_stop<<8)|off,swap);
    for(U i=0;i<16;i++){
        U w=0;
        for(U j=0;j<4;j++)w=(w<<8)|at_data[off+i*4+j];
        d[10+i]=order(w,swap);
    }
#else
    d[0]=0x80030006;d[1]=(U)dma&0xfffffff;
    d[2]=order(0x06c0e080,swap);
    d[3]=order(0x41464f31,swap);
    d[4]=order(0x04100001,swap);
#endif
    d[5]=order((trace[0]<<16)|(beat&65535),swap);
    d[6]=order((trace[2]<<16)|(trace[3]&65535),swap);
    d[7]=order((progress<<24)|(!!*(volatile B*)0x8ccbbb60<<16)|((trace[7]&255)<<8)|errors,swap);
    d[8]=order((trace[6]<<24)|((trace[16]&255)<<16)|((got&255)<<8)|(put_count&255),swap);
}
#else
static void monitor(void){
    static const U colors[]={0x00ff00,0x9900ff,0x0080ff,0xffffff,
                             0xffff00,0x00ffff,0xff80c0,0xff00ff};
    if(phase)trace[32]=phase;
    U c=trace[14]||trace[15]||trace[30]||trace[31]||trace[9]!=1||trace[1]<2?0xff0000:
        trace[26]?0x2080ff:trace[32]==3?0x00ff80:trace[32]?0xff8000:colors[progress];
    if(beat&32)c=(c&0xfefefe)>>1;
    BORD=c;
}
#endif
