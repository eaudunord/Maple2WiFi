#pragma once
// Core 0 owns this snapshot. It survives cache eviction and uses no
// additional Maple transactions. Never hash or format on the bus core.
static struct {
    char disc[17],sha[65],name[48];
    const char *source;
    unsigned prior,stage,session,stamp,seen;
} build_report;

static void patch_hex(char *dst,const uint8_t *src,unsigned bytes){
    static const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<bytes;i++){
        *dst++=digits[src[i]>>4];
        *dst++=digits[src[i]&15];
    }
    *dst=0;
}
static void patch_snapshot(const uint8_t *data,const uint8_t *digest,
                           const char *source,unsigned active_before){
    memset(&build_report,0,sizeof build_report);
    patch_hex(build_report.disc,data+16,8);
    if(digest)patch_hex(build_report.sha,digest,32);
    else strcpy(build_report.sha,"unknown");
    for(unsigned i=0;i<47 && data[80+i];i++){
        unsigned c=data[80+i];
        build_report.name[i]=(c>=32 && c<=126)?c:'?';
    }
    build_report.source=source;
    build_report.prior=active_before;
}
static unsigned patch_report_line(char *buf,unsigned capacity,unsigned now,unsigned live){
    unsigned progress=package_progress;
    if(!progress || package_state!=PKG_READY || !build_report.source)return 0;
    // Every current networking package spans multiple pages. Only the
    // accepted path reads beyond page zero. A new session corroborates
    // this transfer. It cannot attest to individual game hook execution.
    unsigned session=progress==2 && live!=build_report.prior?live:0;
    if(progress==build_report.stage && session==build_report.session &&
       now-build_report.stamp<10000u)return 0;
    if(capacity<224)return 0;
    int n=snprintf(buf,capacity,
        "PATCH_BUILD disc=%s sha256=%s source=%s stage=%s session=%u name=%s\n",
        build_report.disc,build_report.sha,build_report.source,
        session?"session":progress==1?"preview":build_report.seen?"idle":"transfer",
        session,build_report.name);
    if(n<0 || (unsigned)n>=capacity)return 0;
    build_report.stage=progress;
    build_report.session=session;
    if(session)build_report.seen=1;
    build_report.stamp=now;
    return (unsigned)n;
}
