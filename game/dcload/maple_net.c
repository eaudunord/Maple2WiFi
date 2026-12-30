// dcload-ip 2.0.3 Maple-only target. Negotiated virtual Ethernet.
#include "adapter.h"
#include "dcload.h"
#include "net.h"
#include "maple.h"
#include "video.h"
#include "go.h"
#include "disable.h"
#include "transfer.h"
#include "m2w_bulk.h"
#include "loader_unpack.h"
static uint32_t rd(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static void wr(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
#include "digest.h"

#define DEV 0x44433031u
#define LOAD 0x4c443031u
#define A 4u
#define B 2u
#ifdef M2W_PASSTHROUGH
static transfer upload;
static m2w_link link;
static unsigned received,empty_polls,unique_bytes,next_percent,recovering;
static uint8_t stream[1516+M2W_TRANSFER_MAX];
#else
static unsigned *const bundle=(unsigned*)0xac018000;
#endif

static void tick(void){
    // Field pacing for startup, idle polling and game bootstrap.
    volatile unsigned *status=(volatile unsigned*)0xa05f810c;
    unsigned last=*status&1023;
    for(unsigned i=0;i<300000;i++){
        unsigned line=*status&1023;
        if(line<last)return;
        last=line;
    }
}
static unsigned buttons(void){
    unsigned function=0x01000000;
    const volatile unsigned *r=maple_docmd(0,0,9,1,&function);
    return (r[0]&255)==8 && (r[0]>>24)>=2 && r[1]==function ? (~r[2]&(A|B)) : 0;
}
static int page(unsigned cmd,unsigned index,uint8_t *dst,unsigned n){
    unsigned q[3]={cmd,index,0x4d325731};
    for(int i=0;i<3;i++){
        tick();
        const volatile unsigned *r=maple_docmd(3,0,0x80,3,q);
        if(r[0]!=(cmd==DEV?0x05e0c081u:0x33e0c081u) ||
           r[1]!=cmd || r[2]!=q[2] || r[3]!=index)continue;
        for(unsigned j=0;j<n;j++)dst[j]=(uint8_t)(r[4+j/4]>>(24-8*(j%4)));
        return 1;
    }
    return 0;
}
#ifndef M2W_PASSTHROUGH
static int loader_data(unsigned index,uint8_t *dst,unsigned n){
    unsigned q[3]={0x4c443032u,index,0x4d325731};
    for(unsigned retry=0;retry<3;retry++){
        tick();
        const volatile unsigned *r=maple_docmd(3,0,0x80,3,q);
        if(r[0]!=0xffe0c081u || r[1]!=q[0] || r[2]!=index)continue;
        for(unsigned j=0;j<n;j++)dst[j]=(uint8_t)(r[3+j/4]>>(24-8*(j%4)));
        return 1;
    }
    return 0;
}
// Report only the final selection, after image checks. No dependency on a reply.
static void handoff(unsigned release,int pico){
    unsigned q[3]={pico?0x4c503031u:0x4c423031u,release,0x4d325731};
    tick();
    maple_docmd(3,0,0x80,3,q);
}
static int verify(const uint8_t *p,unsigned n,const uint8_t *expected){
    uint8_t hash[32];
    image_digest(p,n,hash);
    return !memcmp(hash,expected,32);
}
static void __attribute__((noreturn)) launch(const uint8_t *p,unsigned n){
    // Forward copy also works for the bundled image immediately above the target.
    volatile uint8_t *dst=(volatile uint8_t*)0xac010000;
    for(unsigned i=0;i<n;i++)dst[i]=p[i];
    *(volatile unsigned*)0xac004004=0xfeedface;
    disable_cache();
    go(0xac010000);
}
static void __attribute__((noreturn)) normal(int bypass){
    unsigned *b=bundle;
    uint8_t *fallback=(uint8_t*)(b+4);
    unsigned size=b[0],mode=b[1],release=b[2],retail=b[3];
    loader_manifest h;
    if(!bypass && page(LOAD,0,(uint8_t*)&h,sizeof h) && loader_shape(&h) && h.release>release){
        uint8_t *packed=(uint8_t*)0x8c300000,*image=(uint8_t*)0x8c400000;
        for(unsigned pos=0;pos<h.packed;pos+=LD_BULK){
            unsigned n=h.packed-pos;
            if(buttons()&B || !loader_data(1+pos/LD_BULK,packed+pos,n<LD_BULK?n:LD_BULK))
                goto bundled;
        }
        if(verify(packed,h.packed,h.packed_sha) && loader_unpack(packed,h.packed,image,h.size) &&
           verify(image,h.size,h.image_sha) && loader_mode(image,h.size,h.mode,retail)){
            handoff(h.release,1);
            launch(image,h.size);
        }
    }
bundled:
    if(size<=LD_IMAGE_LIMIT && retail<=1 && loader_mode(fallback,size,mode,retail)){
        handoff(release,0);
        launch(fallback,size);
    }
    setup_video(FB_RGB0555,0x0464);
    disp_status("Invalid recovery image. Reset.");
    for(;;)tick();
}

#include "splash.h"
static int init(void){
    setup_video(FB_RGB0555,0x0464);
    const uint8_t *p=splash;
    static const uint16_t colors[3][4]={
        {0x0464,0x29ce,0x4e78,0x77df},
        {0x0464,0x158b,0x2622,0x3b99},
        {0x0464,0x214b,0x3e13,0x5b3b}
    };
    while(p[0]|p[1]|p[2]){
        volatile uint16_t *dst=(volatile uint16_t*)0xa5000000+
            (p[0]|p[1]<<8|p[2]<<16);
        unsigned w=p[3],h=p[4],ink=p[5],left=0,run=0;
        p+=6;
        for(unsigned y=0;y<h;y++,dst+=640)for(unsigned x=0;x<w;x++){
            if(!left){run=*p++;left=(run&63)+1;}
            left--;
            if(run>>6)dst[x]=colors[ink][run>>6];
        }
    }
    // Sample held B across the first few fields, without a mode-selection delay.
    for(unsigned i=0;i<4;i++){tick();if(buttons()&B)normal(1);}
    normal(0);
}
// The upstream packet dispatcher remains linked but this image never enters it.
int m2w_accept(const uint8_t *cmd,unsigned n,unsigned port){return 0;}
void m2w_finish_upload(void){for(;;)tick();}
adapter_t adapter_m2w={.name="Maple2WiFi",.init=init};
#else
static int lease(void){
    uint8_t data[8];
    if(!page(DEV,upload.local?3:2,data,8))return 0;
    unsigned local=be32(data),peer=be32(data+4);
    if(!local || (upload.local && upload.local!=local) || (upload.peer && upload.peer!=peer))return 0;
    upload.local=local;upload.peer=peer;
    return 1;
}
static void disarm(void){page(DEV,1,NULL,0);}
static void __attribute__((noreturn)) stopped(void){
    disp_status("Upload stopped. Reset to restart dcload.");
    for(;;)tick();
}
static const volatile uint32_t *bus(void *ctx,uint32_t *data,unsigned words){
    (void)ctx;
    // dc-tool sends a burst, then recovers missing 1440-byte blocks one
    // at a time. A full field per poll adds several fields per recovery.
    // Wait for DMA in maple_docmd and leave a short gap between commands.
    if(upload.bytes && !upload.complete && empty_polls<64 && (data[1]>>24)==2){
        volatile unsigned *sync=(volatile unsigned*)0xa05f810c;
        unsigned last=*sync&1023;
        for(unsigned guard=0,lines=0;guard<30000 && lines<32;guard++){
            unsigned line=*sync&1023;
            if(line!=last){last=line;lines++;}
        }
    }else tick();
    return maple_docmd(3,0,0x80,words,data);
}
static int exchange(const uint8_t *data,unsigned n){
    int got=m2w_exchange(&link,data,n,stream+received,sizeof stream-received);
    if(got<0)return 0;
    if(got)empty_polls=0;
    else if(!n && empty_polls<64)empty_polls++;
    received+=got;
    return 1;
}
static void finish(void){
    received=0;
    m2w_close(&link);
    disarm();
}
static void __attribute__((noreturn)) abort_boot(void){
    finish();
    stopped();
}
int m2w_accept(const uint8_t *cmd,unsigned n,unsigned port){
    if(!accept_command(&upload,cmd,n,port))return 0;
    if(!memcmp(cmd,"LBIN",4)){
        clear_lines(214,24,global_bg_color);
        unique_bytes=recovering=empty_polls=0;
        next_percent=1;
    }
    return 1;
}
static void show_progress(void){
    unsigned percent=unique_bytes*100u/upload.bytes;
    char label[]="Receiving data   0%";
    if(percent>=100){disp_status("Verifying upload...");return;}
    if(percent>=10)label[16]='0'+percent/10;
    label[17]='0'+percent%10;
    disp_status(label);
    next_percent=percent+2;
}
// Called only on the first arrival of each block, after the data copy.
void m2w_progress(unsigned n){
    unique_bytes+=n;
    if(unique_bytes==upload.bytes || unique_bytes*100u>=next_percent*upload.bytes)show_progress();
}
static int transmit(unsigned char *p,int n){
    if(n<54 || n>1514 || p!=raw_pkt_buf+2)abort_boot();
    raw_pkt_buf[0]=n>>8;raw_pkt_buf[1]=n;
    for(unsigned at=0;at<(unsigned)n+2;){
        unsigned chunk=n+2-at;
        if(chunk>link.bytes)chunk=link.bytes;
        if(!exchange(raw_pkt_buf+at,chunk))abort_boot();
        at+=chunk;
    }
    if(!memcmp(p+42,"DBIN",4)){
        upload.complete=!be32(p+50);
        if(upload.complete && recovering)clear_lines(214,24,global_bg_color);
        if(!upload.complete && !recovering){
            recovering=1;
            show_progress();
            draw_string(30,214,"Recovering missing blocks",STR_COLOR);
        }
    }
    return 0;
}
void m2w_finish_upload(void){
    finish();
}
static void poll(int main_loop){
    (void)main_loop;
    char label[]="Maple grant:       bytes";
    unsigned size=link.bytes;
    for(int i=17;i>=14 && size;i--,size/=10)label[i]='0'+size%10;
    draw_string(30,190,label,STR_COLOR);
    for(unsigned count=0;;count++){
        if(!(count%30) && (!lease() || (buttons()&B)))abort_boot();
        if(received<2 || received<be16(stream)+2){
            if(!exchange(NULL,0))abort_boot();
            continue;
        }
        unsigned n=be16(stream);
        if(n<14 || n>1514)abort_boot();
        memcpy(current_pkt,stream+2,n);
        received-=n+2;
        for(unsigned i=0;i<received;i++)stream[i]=stream[n+2+i];
        if(!upload.peer && !lease())abort_boot();
        if(upload.peer && for_client(&upload,current_pkt,n))process_pkt(current_pkt);
    }
}
static void noop(void){}
static int init(void){
    upload.local=upload.peer=upload.bytes=upload.port=upload.complete=0;
    received=empty_polls=unique_bytes=next_percent=recovering=0;
    setup_video(FB_RGB0555,BBA_BG_COLOR);
    draw_string(30,54,"Maple2WiFi / dcload-ip",STR_COLOR);
    disp_status("Waiting for Pico LAN address. B: cancel");
    while(!lease()){
        if(buttons()&B){disarm();stopped();}
    }
    our_ip=upload.local;
    installed_adapter=LAN_MODEL; // Stock dc-tool uses LAN pacing.
    if(m2w_begin(&link,bus,NULL,0x4d32,11,M2W_TRANSFER_MAX)<0)abort_boot();
    return 0;
}
adapter_t adapter_m2w={
    .name="Maple2WiFi / dc-tool-ip -n -x",
    .mac={2,0x4d,0x32,0x57,0,2},
    .init=init,.start=noop,.stop=noop,.loop=poll,.tx=transmit
};
#endif
