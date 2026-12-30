// Stage 1. No filesystem reads or drive changes before choosing stage 2.
#include <kos.h>
#include <malloc.h>
#include "loader_unpack.h"
#include "bundled.h"
#ifdef M2W_BOOT_DISC
#define RETAIL 1
#else
#define RETAIL 0
#endif
static uint32_t rd(const uint8_t *p){uint32_t v;memcpy(&v,p,4);return v;}
static void wr(uint8_t *p,uint32_t v){memcpy(p,&v,4);}
#include "digest.h"
static maple_frame_t frame;
static uint32_t query[3],reply[52];
static unsigned ticket;
static int bypass(void){
    maple_device_t *d=maple_enum_dev(0,0);
    cont_state_t *s=d && (d->info.functions&MAPLE_FUNC_CONTROLLER)?maple_dev_status(d):NULL;
    return s && (s->buttons&CONT_B);
}
static void status(const char *text){
    vid_clear(8,16,32);
    bfont_draw_str(vram_s+640*56+32,640,1,"Maple2WiFi / Bootstrap 1");
    bfont_draw_str(vram_s+640*120+32,640,1,text);
    bfont_draw_str(vram_s+640*184+32,640,1,"Hold B to use the bundled loader.");
}
static int page(unsigned index,uint8_t *dst,unsigned n){
    for(int retry=0;retry<3;retry++){
        if(frame.queued || maple_frame_lock(&frame))return 0;
        maple_frame_init(&frame);
        query[0]=0x4c443031;query[1]=index;query[2]=ticket;
        frame.cmd=0x80;frame.dst_port=3;frame.dst_unit=0;
        frame.send_buf=query;frame.length=3;
        if(maple_queue_frame(&frame))return 0;
        for(unsigned i=0;i<60 && frame.state!=MAPLE_FRAME_VACANT;i++)thd_sleep(2);
        if(frame.state!=MAPLE_FRAME_VACANT)return 0;
        memcpy(reply,frame.recv_buf,sizeof reply);
        if(reply[0]!=0x33e0c081 || reply[1]!=query[0] || reply[2]!=ticket || reply[3]!=index)continue;
        for(unsigned i=4;i<52;i++)reply[i]=__builtin_bswap32(reply[i]);
        memcpy(dst,reply+4,n);
        return 1;
    }
    return 0;
}
static int verified(const uint8_t *data,unsigned size,const uint8_t *digest){
    uint8_t hash[32];image_digest(data,size,hash);
    return !memcmp(hash,digest,32);
}
static void try_update(void){
    loader_manifest h;
    ticket=(unsigned)timer_us_gettime64()|1;
    if(bypass() || !page(0,(uint8_t*)&h,sizeof h) || !loader_shape(&h) ||
       h.release<=BUNDLED_RELEASE)return;
    uint8_t *src=memalign(32,h.packed),*image=memalign(32,h.size);
    if(!src || !image)goto fallback;
    uint64_t start=timer_us_gettime64();
    for(unsigned pos=0;pos<h.packed;pos+=LD_PAGE){
        if(!(pos%(LD_PAGE*32))){
            char msg[60];
            snprintf(msg,sizeof msg,"Loading stage 2 v%u from Pico   %u%%",h.release,pos*100/h.packed);
            status(msg);
        }
        unsigned n=h.packed-pos;
        if(bypass() || timer_us_gettime64()-start>60000000u ||
           !page(1+pos/LD_PAGE,src+pos,n<LD_PAGE?n:LD_PAGE))goto fallback;
    }
    if(verified(src,h.packed,h.packed_sha) && loader_unpack(src,h.packed,image,h.size) &&
       verified(image,h.size,h.image_sha) && loader_mode(image,h.size,h.mode,RETAIL) && !bypass())
        arch_exec(image,h.size);
fallback:
    free(src);free(image);
    status("Using bundled stage 2.");thd_sleep(500);
}
int main(void){
    vid_set_mode(DM_640x480,PM_RGB565);
    status("Checking port D for a newer loader...");
    thd_sleep(350);
    try_update();
    if(loader_mode(bundled,sizeof bundled,BUNDLED_MODE,RETAIL))arch_exec(bundled,sizeof bundled);
    status("Bundled loader invalid. Reset to exit.");
    for(;;)thd_sleep(500);
}
