#include <kos.h>
#include <malloc.h>
#include <arch/cache.h>
#include "install.h"
extern uint8_t transfer[],transfer_end[];
extern uint32_t source,words;
#define IP_SIZE 32768u
static void show(const char *text) {
    vid_clear(8,16,32);
    bfont_draw_str(vram_s+640*170+42,640,1,"Maple2WiFi   /   Katana shared hook 01");
    bfont_draw_str(vram_s+640*220+42,640,1,text);
}
static void stop(const char *text) {
    show(text);
    bfont_draw_str(vram_s+640*270+42,640,1,"Reset and check the stock disc revision.");
    for(;;)thd_sleep(250);
}
int main(void) {
    vid_set_mode(DM_640x480,PM_RGB565);
    show("Select stock game with the drive button.");
    int state=0,type=0;
    while(cdrom_get_status(&state,&type)!=ERR_OK || type!=CD_GDROM ||
          (state!=CD_STATUS_PAUSED && state!=CD_STATUS_STANDBY) || cdrom_reinit()!=ERR_OK)
        thd_sleep(250);
    show("Checking disc identity...");
    uint8_t *ip=memalign(32,IP_SIZE);
    if(!ip || cdrom_read_sectors(ip,45150,16)!=ERR_OK)stop("Cannot read IP.BIN.");
    const Release *r=identify(ip);
    if(!r)stop("Disc is not on the test list.");
    unsigned total=(IP_SIZE+r->bytes+31)&~31u;
    uint8_t *image=memalign(32,total);
    if(!image || (uintptr_t)image<0x8c010000 || (uintptr_t)image+total>0x8cf00000)
        stop("Not enough staging memory.");
    memcpy(image,ip,IP_SIZE);
    free(ip);
    uint8_t *game=image+IP_SIZE;
    memset(game+r->bytes,0,total-IP_SIZE-r->bytes);
    file_t fd=fs_open("/cd/1ST_READ.BIN",O_RDONLY);
    if(fd<0 || fs_total(fd)!=r->bytes)stop("Wrong executable size.");
    unsigned pos=0;
    while(pos<r->bytes) {
        ssize_t n=fs_read(fd,game+pos,r->bytes-pos);
        if(n<=0)stop("Disc read failed.");
        pos+=n;
    }
    fs_close(fd);
    show("Checking G2, DTE, timer and Maple...");
    Plan plan;
    if(!install(game,pos,r,&plan))stop("Stock CRC or library mismatch.");
    show("G2 ID and Maple DTE installed.");
    bfont_draw_str(vram_s+640*270+42,640,1,r->product_version);
    thd_sleep(1100);
    source=(uintptr_t)image | 0x20000000u;
    words=total/4;
    dcache_flush_range((uintptr_t)image,total);
    arch_exec_at(transfer,transfer_end-transfer,0xacf00000);
    return 0;
}
